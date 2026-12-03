import { EventType, Phase, type Lane, type LaneEvent, type Span } from "./telemetry";
import { colorOf, shortName } from "./versions";

const WINDOW_SECONDS = 60;

const MARKS: Record<number, string> = {
  [EventType.Rejected]: "rejected",
  [EventType.RolledBack]: "rolled back",
  [EventType.Revived]: "restarted",
};

function phaseText(lane: Lane): string {
  switch (lane.phase) {
    case Phase.Shadow:
      return `${shortName(lane.other)} in shadow: ${lane.streak} of ${lane.gate} checks passed`;
    case Phase.Cutover:
      return "Swapping";
    case Phase.Probation:
      return `${shortName(lane.other)} on standby: ${lane.streak} of ${lane.gate}`;
    case Phase.Revive:
      return "Restarting from checkpoint";
    case Phase.Down:
      return "Not running";
    default:
      return "Steady";
  }
}

interface Props {
  title: string;
  lane: Lane;
  spans: Span[];
  events: LaneEvent[];
  now: number;
}

/** A lane's recent past: a band in each version's colour, and what happened when. */
export function Ribbon({ title, lane, spans, events, now }: Props) {
  const start = now - WINDOW_SECONDS;
  const percent = (t: number) => ((Math.max(t, start) - start) / WINDOW_SECONDS) * 100;
  const recorded = Math.max(start, spans[0]?.from ?? now);
  const gating = lane.phase === Phase.Shadow || lane.phase === Phase.Probation;

  return (
    <section className="lane">
      <header>
        <h2>{title}</h2>
        <p>{phaseText(lane)}</p>
      </header>
      <div className="ribbon">
        {spans
          .filter((s) => s.to > start)
          .map((s) => (
            <div
              key={s.from}
              className="band"
              style={{
                left: `${percent(s.from)}%`,
                width: `${percent(s.to) - percent(s.from)}%`,
                background: colorOf(s.version),
              }}
            >
              {percent(s.to) - percent(s.from) > 8 && <span>{shortName(s.version)}</span>}
            </div>
          ))}
        {events
          .filter((e) => e.t > recorded && e.type in MARKS)
          .map((e) => (
            <div key={e.id} className="mark" style={{ left: `${percent(e.t)}%` }}>
              <span>{MARKS[e.type]}</span>
            </div>
          ))}
      </div>
      <div className="gate">
        {gating && (
          <div
            style={{
              width: `${Math.min(100, (lane.streak / lane.gate) * 100)}%`,
              background: colorOf(lane.phase === Phase.Shadow ? lane.other : lane.active),
            }}
          />
        )}
      </div>
    </section>
  );
}
