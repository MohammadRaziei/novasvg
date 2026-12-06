import React, {useMemo, useState} from 'react';
import useBaseUrl from '@docusaurus/useBaseUrl';
import styles from './bench.module.css';
import {bench, engines, hasData, REFERENCE, type Cell, type Grade} from './types';

// Every sample with every engine's render, its time, its RMSE against Chromium and its visual defect grade. The pictures are made by the
// benchmark run in CI (static/benchmarks/renders/<engine>/<sample>.png); where one is missing the card says so.

const PAGE = 12;
const GRADE_NAME: Record<Grade, string> = {0: 'accurate', 1: 'defective', 2: 'broken'};

function Tile({engine, sample, cell}: {engine: string; sample: string; cell: Cell | undefined}) {
  const src = useBaseUrl(`/benchmarks/renders/${engine}/${sample}.png`);
  const label = bench.summary?.[engine]?.label ?? engine;
  const ms = cell?.seconds == null ? null : cell.seconds * 1000;
  return (
    <figure className={`${styles.tile} ${engine === 'novasvg' ? styles.nova : ''}`} style={{margin: 0}}>
      <a className={styles.pic} href={src} target="_blank" rel="noreferrer" title="Open the render at full size">
        {cell?.ok && cell.png ? (
          <img src={src} alt={`${label}: ${sample}`} loading="lazy" />
        ) : (
          <span className={styles.nopic}>{cell?.error ? 'failed' : 'no render'}</span>
        )}
      </a>
      <figcaption className={styles.meta}>
        <span className={styles.name}>{label}</span>
        <span className={styles.nums}>
          {ms === null ? 'n/a' : `${ms < 10 ? ms.toFixed(2) : ms.toFixed(1)} ms`}
          {cell?.rmse != null && ` · RMSE ${cell.rmse.toFixed(1)}`}
        </span>
        {engine !== REFERENCE &&
          (cell?.vdg === undefined ? (
            <span className={`${styles.pill} ${styles.pn}`}>not graded</span>
          ) : (
            <>
              <span className={`${styles.pill} ${styles[`p${cell.vdg}`]}`} title={bench.metrics?.vdg?.scale?.[String(cell.vdg)]}>
                {GRADE_NAME[cell.vdg]}
              </span>
              {cell.vdg_note && <span className={styles.note}>{cell.vdg_note}</span>}
            </>
          ))}
      </figcaption>
    </figure>
  );
}

export default function Gallery() {
  const [query, setQuery] = useState('');
  const [only, setOnly] = useState<'all' | 'differs'>('all');
  const [shown, setShown] = useState(PAGE);

  const samples = useMemo(() => {
    if (!hasData) return [];
    const q = query.trim().toLowerCase();
    return bench.files!.filter((f) => {
      if (q && !`${f.name} ${f.desc ?? ''}`.toLowerCase().includes(q)) return false;
      if (only === 'differs') {
        return engines.some((e) => e !== REFERENCE && (bench.matrix![f.name]?.[e]?.vdg ?? 0) > 0);
      }
      return true;
    });
  }, [query, only]);

  // a link to #sample-name must find its sample even when it is further down than the first page
  React.useEffect(() => {
    const id = decodeURIComponent(window.location.hash.slice(1));
    const at = bench.files?.findIndex((f) => f.name === id) ?? -1;
    if (at >= shown) setShown(at + 1);
  }, []);

  if (!hasData) {
    return <div className={styles.empty}>The benchmark has not been run for this build: <code>benchmarks/outputs/benchmark.json</code> is missing.</div>;
  }
  const grades = bench.metrics?.vdg;
  return (
    <div className={styles.root}>
      <div className={styles.tools}>
        <input type="search" placeholder="Filter samples" aria-label="Filter samples" value={query} onChange={(e) => { setQuery(e.target.value); setShown(PAGE); }} />
        <select aria-label="Which samples" value={only} onChange={(e) => { setOnly(e.target.value as 'all' | 'differs'); setShown(PAGE); }}>
          <option value="all">All samples</option>
          <option value="differs">Where an engine is defective or broken</option>
        </select>
        <span className={styles.count}>{samples.length} of {bench.files!.length} samples</span>
      </div>
      {grades && (
        <p className={styles.notice}>
          {grades.name}: {Object.entries(grades.scale).map(([g, text]) => `${g} ${text.split(':')[0]}`).join(', ')}. Lower is better.
        </p>
      )}
      {samples.slice(0, shown).map((f) => (
        <section key={f.name} id={f.name} className={styles.sample}>
          <h3>
            <a href={`#${f.name}`}>{f.name}<span className={styles.hash}>#</span></a>
          </h3>
          {f.desc && <p className={styles.desc}>{f.desc}</p>}
          <div className={styles.row}>
            {engines.map((e) => (
              <Tile key={e} engine={e} sample={f.name} cell={bench.matrix![f.name]?.[e]} />
            ))}
          </div>
        </section>
      ))}
      {shown < samples.length && (
        <button className={`button button--secondary ${styles.more}`} onClick={() => setShown(shown + PAGE)}>
          Show {Math.min(PAGE, samples.length - shown)} more
        </button>
      )}
    </div>
  );
}
