import { Ribbon } from "./Ribbon";
import { Rig } from "./Rig";
import { EventType, useTelemetry, type LaneEvent, type Sample } from "./telemetry";

const HEADLINE_SECONDS = 8;
// ?deadlines=off hides the deadline count, for emulators, where it means nothing.
const SHOW_DEADLINES = new URLSearchParams(window.location.search).get("deadlines") !== "off";

const count = (n: number) => n.toLocaleString("en-US");

function Tally({ value, label, bad }: { value: string; label: string; bad?: boolean }) {
  return (
    <div className={bad ? "tally bad" : "tally"}>
      <strong>{value}</strong>
      <span>{label}</span>
    </div>
  );
}

function Tallies({ sample }: { sample: Sample }) {
  const { loop, plant, lanes } = sample;
  const dropped = lanes[0].dropped + lanes[1].dropped;
  return (
    <div className="tallies">
      {loop && SHOW_DEADLINES && (
        <Tally value={`${count(loop.ticks - loop.missed)} of ${count(loop.ticks)}`} label="deadlines met" bad={loop.missed > 0} />
      )}
      <Tally value={count(lanes[0].swaps + lanes[1].swaps)} label="live swaps" />
      <Tally value={count(dropped)} label="requests dropped" bad={dropped > 0} />
      <Tally value={count(plant.falls)} label="falls" bad={plant.falls > 0} />
    </div>
  );
}

function isBad(event: LaneEvent): boolean {
  return event.type === EventType.Rejected || event.type === EventType.RolledBack || event.type === EventType.Failed;
}

export function App() {
  const { connected, sample, spans } = useTelemetry();

  if (!sample) {
    return <main className="empty">Waiting for the machine. Start baton-plant, baton-front and baton-loop.</main>;
  }
  const latest = sample.events[sample.events.length - 1];
  const headline = latest && sample.t - latest.t < HEADLINE_SECONDS ? latest : undefined;

  return (
    <main>
      <header className="top">
        <h1>Baton</h1>
        <Tallies sample={sample} />
      </header>
      <p className={headline && isBad(headline) ? "headline bad" : "headline"} aria-live="polite">
        {!connected ? "Connection lost. Retrying." : (headline?.text ?? "Balancing")}
      </p>
      <Rig sample={sample} />
      <div className="lanes">
        {(["Controller", "Motor driver"] as const).map((title, i) => (
          <Ribbon
            key={title}
            title={title}
            lane={sample.lanes[i]!}
            spans={spans[i]!}
            events={sample.events.filter((e) => e.lane === i)}
            now={sample.t}
          />
        ))}
      </div>
    </main>
  );
}
