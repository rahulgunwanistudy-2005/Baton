import { useEffect, useRef, useState } from "react";
import { Phase, type Sample } from "./telemetry";
import { colorOf, shortName } from "./versions";

// One metre is this many drawing units. The track is 2.4 m, as in the simulator.
const METRE = 400;
const TRACK = 1.2 * METRE;
const RAIL_Y = 350;
const POLE = 1.0 * METRE * 0.7;
const DEG = 180 / Math.PI;

interface Pose {
  x: number;
  theta: number;
}

function Pole({ theta, color, ghost }: { theta: number; color: string; ghost?: boolean }) {
  return (
    <g transform={`rotate(${theta * DEG})`}>
      <line
        y2={-POLE}
        stroke={color}
        strokeWidth={ghost ? 3 : 14}
        strokeLinecap="round"
        strokeDasharray={ghost ? "10 9" : undefined}
      />
      <circle
        cy={-POLE}
        r={20}
        fill={ghost ? "none" : color}
        stroke={color}
        strokeWidth={ghost ? 3 : 0}
        strokeDasharray={ghost ? "8 7" : undefined}
      />
    </g>
  );
}

/** After a rejection the ghost stays where it fell for a moment. */
function useFallenGhost(ghost: Pose | undefined, version: string) {
  const last = useRef<{ pose: Pose; version: string }>();
  const [fallen, setFallen] = useState<{ pose: Pose; version: string }>();

  useEffect(() => {
    if (ghost) {
      last.current = { pose: ghost, version };
      setFallen(undefined);
      return;
    }
    const final = last.current;
    last.current = undefined;
    if (!final || Math.abs(final.pose.theta) < 0.3) {
      return;
    }
    setFallen(final);
    const timer = setTimeout(() => setFallen(undefined), 4000);
    return () => clearTimeout(timer);
  }, [ghost === undefined, ghost?.theta]);

  return fallen;
}

function Ghost({ pose, version, fallen }: { pose: Pose; version: string; fallen?: boolean }) {
  const color = colorOf(version);
  const x = pose.x * METRE;
  const theta = fallen ? (Math.sign(pose.theta) * Math.PI) / 2 : pose.theta;
  return (
    <g transform={`translate(${x} ${RAIL_Y - 34})`}>
      <Pole theta={theta} color={color} ghost />
      <rect x={-62} y={-24} width={124} height={48} rx={8} fill="none" stroke={color} strokeWidth={3} strokeDasharray="10 9" />
    </g>
  );
}

export function Rig({ sample }: { sample: Sample }) {
  const [controller, driver] = sample.lanes;
  const { x, theta, force } = sample.plant;
  const cart = colorOf(controller.active);
  const motor = colorOf(driver.active);
  const ghost = controller.phase === Phase.Shadow ? controller.ghost : undefined;
  const fallen = useFallenGhost(ghost, controller.other);
  const arrow = Math.max(-150, Math.min(150, force * 14));

  return (
    <svg className="rig" viewBox="-600 0 1200 470" role="img" aria-label="Inverted pendulum on a cart, live">
      {/* Track, end stops and centre mark */}
      <line className="rail" x1={-TRACK - 60} x2={TRACK + 60} y1={RAIL_Y} y2={RAIL_Y} />
      {[-TRACK, TRACK].map((end) => (
        <rect key={end} className="stop" x={end - 5} y={RAIL_Y - 30} width={10} height={60} rx={3} />
      ))}
      {Array.from({ length: 13 }, (_, i) => (i - 6) * 0.2 * METRE).map((tick) => (
        <line key={tick} className="tick" x1={tick} x2={tick} y1={RAIL_Y + 12} y2={RAIL_Y + (tick === 0 ? 46 : 24)} />
      ))}

      {/* Motor: wears the driver's colour */}
      <g transform={`translate(${TRACK + 60} ${RAIL_Y})`}>
        <circle r={34} fill={motor} />
        <circle r={11} className="hub" />
        <text className="part" y={68} textAnchor="middle" fill={motor}>driver {shortName(driver.active)}</text>
      </g>

      {fallen && <Ghost pose={fallen.pose} version={fallen.version} fallen />}
      {ghost && <Ghost pose={ghost} version={controller.other} />}

      {/* Cart and pole: wear the controller's colour */}
      <g transform={`translate(${x * METRE} ${RAIL_Y - 34})`}>
        <Pole theta={theta} color={cart} />
        <rect x={-62} y={-24} width={124} height={48} rx={8} fill={cart} />
        <circle r={9} className="hub" />
        <circle cx={-36} cy={26} r={11} className="wheel" />
        <circle cx={36} cy={26} r={11} className="wheel" />
        <line className="force" x1={0} x2={arrow} y1={70} y2={70} />
        <circle className="force-tip" cx={arrow} cy={70} r={7} />
        <text className="part" x={0} y={118} textAnchor="middle" fill={cart}>
          controller {shortName(controller.active)}
        </text>
      </g>
    </svg>
  );
}
