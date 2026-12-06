// The shape of benchmarks/outputs/benchmark.json (made by benchmarks/report/gather.py), as far as the benchmark components read it.
import raw from '@site/src/generated/benchmark.json';

export type Grade = 0 | 1 | 2;

export type Cell = {
  ok: boolean;
  seconds: number | null;
  rmse: number | null;
  error?: string | null;
  png?: string | null;
  vdg?: Grade;
  vdg_note?: string;
};

export type Summary = {
  label: string;
  version: string;
  ok: number;
  total: number;
  avg_ms: number | null;
  total_ms: number | null;
  rmse: number | null;
  vdg?: {'0': number; '1': number; '2': number; rated: number; total: number};
};

export type Sample = {name: string; filename?: string; desc?: string; render_w?: number; render_h?: number};

export type Bench = {
  generated?: string;
  width?: number;
  height?: number;
  runs?: number;
  engine_load_errors?: Record<string, string>;
  metrics?: Record<string, {name: string; abbr: string; scale: Record<string, string>; method?: string}>;
  summary?: Record<string, Summary>;
  files?: Sample[];
  matrix?: Record<string, Record<string, Cell>>;
};

export const bench = raw as unknown as Bench;
export const REFERENCE = 'ground_truth';
export const hasData = Boolean(bench.summary && bench.files && bench.matrix);

/** The engines in the order of the digest, the reference first. */
export const engines = Object.keys(bench.summary ?? {});
