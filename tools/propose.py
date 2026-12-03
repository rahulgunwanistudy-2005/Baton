#!/usr/bin/env python3
"""Ask a language model for new controller gains and build them as `controller-proposed`.

The model proposes; Baton decides. The model returns four numbers and never any code, and
this tool never deploys. The operator runs `baton deploy`, and the proposal then has to pass
the same shadow check and probation as any other version.

Usage: propose.py <build directory> "<what to improve>"
Needs: pip install anthropic, and an API key in ANTHROPIC_API_KEY.
"""
import argparse
import json
import math
import subprocess
import sys

MODEL = "claude-opus-5-5"
GAIN_LIMIT = 500.0
GAINS = ("K_X_GAIN", "K_V_GAIN", "K_THETA_GAIN", "K_OMEGA_GAIN")
SCHEMA = {
    "type": "object",
    "properties": {**{name: {"type": "number"} for name in GAINS},
                   "rationale": {"type": "string"}},
    "required": [*GAINS, "rationale"],
    "additionalProperties": False,
}
PROMPT = """\
Choose state-feedback gains for an inverted pendulum on a cart.

force = K_X_GAIN * (x - target) + K_V_GAIN * v + K_THETA_GAIN * theta + K_OMEGA_GAIN * omega

Cart 1.0 kg, pole 0.1 kg, half-length 0.5 m, g 9.81 m/s^2, cart friction 0.1 N s/m, force
limited to 20 N, control rate 500 Hz. theta is the angle from upright in radians. A gain set that works is
7.746, 9.378, 60.228, 15.503; all four gains must stay positive. The force must not change by
more than 12 N between two periods. The version is simulated and then checked against the
running controller before it is used.

Goal: {goal}
Give the gains and one sentence of rationale."""


class ProposalError(Exception):
    """The model gave no usable proposal."""


def ask(client, goal):
    """Return the checked proposal: a dict of the four gains plus `rationale`."""
    response = client.beta.messages.create(
        model=MODEL,
        max_tokens=16000,
        output_config={"effort": "high", "format": {"type": "json_schema", "schema": SCHEMA}},
        betas=["server-side-fallback-2026-07-01"],
        fallbacks="default",
        messages=[{"role": "user", "content": PROMPT.format(goal=goal)}],
    )
    if response.stop_reason != "end_turn":
        raise ProposalError(f"the model stopped early: {response.stop_reason}")
    proposal = json.loads(next(b.text for b in response.content if b.type == "text"))
    for name in GAINS:
        value = proposal[name]
        if not math.isfinite(value) or not 0 < value <= GAIN_LIMIT:
            raise ProposalError(f"{name} = {value} is outside (0, {GAIN_LIMIT:g}]")
    return proposal


def build(build_dir, proposal):
    defines = ";".join(f"{name}={float(proposal[name]):.6f}" for name in GAINS)
    subprocess.run(["cmake", build_dir, f"-DBATON_PROPOSED={defines}"], check=True,
                   stdout=subprocess.DEVNULL)
    subprocess.run(["cmake", "--build", build_dir, "--target", "controller-proposed"],
                   check=True, stdout=subprocess.DEVNULL)


def main():
    parser = argparse.ArgumentParser(description="Propose a controller version.")
    parser.add_argument("build_dir")
    parser.add_argument("goal")
    args = parser.parse_args()

    import anthropic

    try:
        proposal = ask(anthropic.Anthropic(), args.goal)
    except (ProposalError, anthropic.APIStatusError, anthropic.APIConnectionError) as error:
        sys.exit(f"propose: {error}")
    build(args.build_dir, proposal)
    for name in GAINS:
        print(f"{name:13} {proposal[name]:g}")
    print(proposal["rationale"])
    print("\nBuilt. Try it with: baton deploy controller controller-proposed")


if __name__ == "__main__":
    main()
