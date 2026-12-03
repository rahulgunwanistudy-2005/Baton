/** Colour means version. Every place a version appears, it wears the same colour. */
const PALETTE = ["#1f5fbf", "#0b8f6a", "#b3402e", "#7a4fb5", "#b07a10", "#0d7f93"];

const assigned = new Map<string, string>();

export function colorOf(version: string): string {
  let color = assigned.get(version);
  if (!color) {
    // The major number picks the colour, so controller v2 and driver v2 match.
    const major = Number(/-v(\d+)/.exec(version)?.[1] ?? assigned.size + 1);
    const minor = /-v\d+\.(\d+)/.test(version) ? 3 : 0;
    color = PALETTE[(major - 1 + minor) % PALETTE.length]!;
    assigned.set(version, color);
  }
  return color;
}

/** "controller-v2-lqr" reads as "v2 lqr". */
export function shortName(version: string): string {
  return version.replace(/^[a-z]+-(?=v\d)/, "").replace(/-/g, " ");
}
