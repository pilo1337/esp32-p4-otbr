// The types the page and the packet analyzer share. Types only: the worker's source runs on its own.

/** The analyzer's three files as they come from the CDN; the last two are gzipped. */
export type AnalyzerFiles = { js: ArrayBuffer; wasmGz: ArrayBuffer; dataGz: ArrayBuffer };

/** Why there is no analyzer. `status` is the HTTP status when the CDN answered with an error. */
export type LoadFailure = {
  kind: 'unreachable' | 'refused' | 'unsupported';
  detail: string;
  status?: number;
};
