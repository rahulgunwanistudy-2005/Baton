import { useEffect, useState } from "react";

export const Phase = { Steady: 0, Shadow: 1, Cutover: 2, Probation: 3, Revive: 4, Down: 5 } as const;

export const EventType = {
  Deploy: 1,
  Promoted: 2,
  Rejected: 3,
  Committed: 4,
  RolledBack: 5,
  Revived: 6,
  Soaked: 7,
  Failed: 8,
} as const;

export interface Lane {
  active: string;
  other: string;
  phase: number;
  streak: number;
  gate: number;
  requests: number;
  dropped: number;
  held: number;
  swaps: number;
  rollbacks: number;
  rejects: number;
  revives: number;
  output: number;
  otherOutput: number;
  ghost?: { x: number; theta: number };
}

export interface LaneEvent {
  id: number;
  t: number;
  lane: number;
  type: number;
  text: string;
}

export interface Sample {
  t: number;
  plant: { x: number; theta: number; force: number; falls: number; pushes: number };
  loop?: { ticks: number; missed: number; errors: number };
  lanes: [Lane, Lane];
  events: LaneEvent[];
}

/** A stretch of time during which one version was in charge of a lane. */
export interface Span {
  version: string;
  from: number;
  to: number;
}

export interface Feed {
  connected: boolean;
  sample?: Sample;
  spans: [Span[], Span[]];
}

const HISTORY_SECONDS = 180;

function extend(spans: Span[], version: string, t: number): Span[] {
  const last = spans[spans.length - 1];
  if (last && last.version === version) {
    return [...spans.slice(0, -1), { ...last, to: t }];
  }
  const closed = last ? [...spans.slice(0, -1), { ...last, to: t }] : [];
  return [...closed, { version, from: t, to: t }].filter((s) => s.to >= t - HISTORY_SECONDS);
}

function advance(feed: Feed, sample: Sample): Feed {
  // The clock going backwards means the front restarted: begin a new history.
  const restarted = feed.sample !== undefined && sample.t < feed.sample.t;
  const [a, b]: [Span[], Span[]] = restarted ? [[], []] : feed.spans;
  return {
    connected: true,
    sample,
    spans: [
      extend(a, sample.lanes[0].active, sample.t),
      extend(b, sample.lanes[1].active, sample.t),
    ],
  };
}

export function useTelemetry(): Feed {
  const [feed, setFeed] = useState<Feed>({ connected: false, spans: [[], []] });

  useEffect(() => {
    const source = new EventSource("/events");
    source.onmessage = (message) => {
      const sample = JSON.parse(message.data) as Sample;
      setFeed((previous) => advance(previous, sample));
    };
    source.onerror = () => setFeed((previous) => ({ ...previous, connected: false }));
    return () => source.close();
  }, []);

  return feed;
}
