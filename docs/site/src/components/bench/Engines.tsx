import React from 'react';
import styles from './bench.module.css';
import {bench, engines, hasData, REFERENCE, type Summary} from './types';

// One card per engine: how fast it is, how many of the 60 renders are accurate, and the RMSE against Chromium. Everything is drawn from
// benchmarks/outputs/benchmark.json; there is nothing to configure.

const fmt = (ms: number | null) => (ms === null ? 'n/a' : ms < 10 ? ms.toFixed(2) : ms.toFixed(1));

/** Bar widths for the average time on a log scale: the engines differ by two orders of magnitude, so a linear bar would show only the slowest. */
function logWidth(ms: number, min: number, max: number): number {
  if (max <= min) return 100;
  return Math.max(4, (100 * (Math.log(ms) - Math.log(min / 2))) / (Math.log(max) - Math.log(min / 2)));
}

function Grades({s}: {s: Summary}) {
  const v = s.vdg;
  if (!v || !v.rated) return <p className={styles.sub}>not graded</p>;
  const total = v.total || v.rated;
  const label = bench.metrics?.vdg?.scale ?? {};
  return (
    <>
      <div className={styles.value}>
        {v['0']} <small>of {total} accurate</small>
      </div>
      <div className={styles.stack} role="img" aria-label={`${v['0']} accurate, ${v['1']} defective, ${v['2']} broken`}>
        <span className={styles.seg0} style={{width: `${(100 * v['0']) / total}%`}} title={label['0']} />
        <span className={styles.seg1} style={{width: `${(100 * v['1']) / total}%`}} title={label['1']} />
        <span className={styles.seg2} style={{width: `${(100 * v['2']) / total}%`}} title={label['2']} />
      </div>
      <div className={styles.counts}>
        <span><i className={`${styles.dot} ${styles.seg0}`} />{v['0']} accurate</span>
        <span><i className={`${styles.dot} ${styles.seg1}`} />{v['1']} defective</span>
        <span><i className={`${styles.dot} ${styles.seg2}`} />{v['2']} broken</span>
      </div>
    </>
  );
}

export default function Engines() {
  if (!hasData) {
    return <div className={styles.empty}>The benchmark has not been run for this build: <code>benchmarks/outputs/benchmark.json</code> is missing.</div>;
  }
  const summary = bench.summary!;
  const contenders = engines.filter((k) => k !== REFERENCE);
  const times = contenders.map((k) => summary[k].avg_ms).filter((t): t is number => t !== null);
  const min = Math.min(...times);
  const max = Math.max(...times);
  const nova = summary.novasvg?.avg_ms ?? null;
  return (
    <div className={styles.root}>
      <div className={styles.cards}>
        {contenders.map((k) => {
          const s = summary[k];
          const rel = nova !== null && s.avg_ms !== null && k !== 'novasvg' ? s.avg_ms / nova : null;
          return (
            <article key={k} className={`${styles.card} ${k === 'novasvg' ? styles.nova : ''}`}>
              <div className={styles.head}>
                <h3>{s.label}</h3>
                <span className={styles.version}>{s.version}</span>
              </div>
              <div className={styles.metric}>
                <span className={styles.label}>Speed, average per SVG</span>
                <div className={styles.value}>
                  {fmt(s.avg_ms)} <small>ms</small>
                </div>
                {s.avg_ms !== null && (
                  <div className={styles.track}>
                    <span className={styles.fill} style={{width: `${logWidth(s.avg_ms, min, max)}%`}} />
                  </div>
                )}
                {rel !== null && (
                  <span className={styles.sub}>
                    {rel >= 1 ? `${rel.toFixed(1)}× the time of novasvg` : `${(1 / rel).toFixed(1)}× faster than novasvg`}
                  </span>
                )}
              </div>
              <div className={styles.metric}>
                <span className={styles.label}>Accuracy against Chromium</span>
                <Grades s={s} />
              </div>
              <div className={styles.metric}>
                <span className={styles.label}>RMSE, average (0 to 255)</span>
                <div className={styles.value}>{s.rmse === null ? 'n/a' : s.rmse.toFixed(1)}</div>
                <span className={styles.sub}>{s.ok} of {s.total} samples rendered</span>
              </div>
            </article>
          );
        })}
        {summary[REFERENCE] && (
          <article className={`${styles.card} ${styles.reference}`}>
            <div className={styles.head}>
              <h3>{summary[REFERENCE].label}</h3>
              <span className={styles.version}>{summary[REFERENCE].version}</span>
            </div>
            <div className={styles.metric}>
              <span className={styles.label}>Average per SVG</span>
              <div className={styles.value}>
                {fmt(summary[REFERENCE].avg_ms)} <small>ms</small>
              </div>
            </div>
            <p className={styles.notice}>
              The reference every render is compared with, not a competitor: its time includes opening the SVG in a browser page and taking a
              screenshot, so it is not comparable with the others.
            </p>
          </article>
        )}
      </div>
      <p className={styles.notice}>
        {bench.width}×{bench.height} px, median of {bench.runs} runs per sample, measured {bench.generated}. The time bars use a log scale.
        {Object.keys(bench.engine_load_errors ?? {}).length > 0 && ` Not run: ${Object.keys(bench.engine_load_errors!).join(', ')}.`}
      </p>
    </div>
  );
}
