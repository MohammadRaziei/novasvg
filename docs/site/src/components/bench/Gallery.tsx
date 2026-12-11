import React, {useCallback, useEffect, useMemo, useRef, useState} from 'react';
import {createPortal} from 'react-dom';
import useBaseUrl from '@docusaurus/useBaseUrl';
import styles from './bench.module.css';
import {bench, engines, hasData, REFERENCE, type Cell, type Grade} from './types';

// Every sample with every engine's render, its time, its RMSE against Chromium and its visual defect grade. The pictures are made by the
// benchmark run in CI (static/benchmarks/renders/<engine>/<sample>.png); where one is missing the card says so.

// The samples are drawn PAGE at a time and the next PAGE when the end of the list comes near the screen (no button): a render
// is an image, and the images are loaded lazily too, so the page stays light however long the list is.
const PAGE = 12;
const AHEAD = '1500px'; // how far before the end of the list the next page is drawn
const GRADE_NAME: Record<Grade, string> = {0: 'accurate', 1: 'defective', 2: 'broken'};

function Caption({engine, cell}: {engine: string; cell: Cell | undefined}) {
  const label = bench.summary?.[engine]?.label ?? engine;
  const ms = cell?.seconds == null ? null : cell.seconds * 1000;
  return (
    <>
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
    </>
  );
}

// The card opens the viewer: the whole card answers a click, and the picture is a button so that the keyboard reaches it too.
function Tile({engine, sample, cell, onOpen}: {engine: string; sample: string; cell: Cell | undefined; onOpen: () => void}) {
  const src = useBaseUrl(`/benchmarks/renders/${engine}/${sample}.png`);
  const label = bench.summary?.[engine]?.label ?? engine;
  return (
    <figure className={`${styles.tile} ${engine === 'novasvg' ? styles.nova : ''}`} style={{margin: 0}} onClick={onOpen}>
      <button type="button" className={styles.pic} aria-haspopup="dialog" title="Open the render large">
        {cell?.ok && cell.png ? (
          <img src={src} alt={`${label}: ${sample}`} loading="lazy" />
        ) : (
          <span className={styles.nopic}>{cell?.error ? 'failed' : 'no render'}</span>
        )}
      </button>
      <figcaption className={styles.meta}>
        <Caption engine={engine} cell={cell} />
      </figcaption>
    </figure>
  );
}

const FOCUSABLE = 'button:not([disabled]), a[href], [tabindex]:not([tabindex="-1"])';

// A render at full size, with its numbers. Left and right go to the next engine of the sample, up and down to the next sample; Escape,
// the backdrop and the close button close it, and the focus goes back to the card it came from.
function Viewer({names, at, onMove, onClose}: {names: string[]; at: {sample: string; engine: string}; onMove: (sample: string, engine: string) => void; onClose: () => void}) {
  const {sample, engine} = at;
  const cell = bench.matrix![sample]?.[engine];
  const src = useBaseUrl(`/benchmarks/renders/${engine}/${sample}.png`);
  const label = bench.summary?.[engine]?.label ?? engine;
  const dialog = useRef<HTMLDivElement>(null);
  const e = engines.indexOf(engine);
  const n = names.indexOf(sample);
  const goEngine = (step: number) => engines[e + step] !== undefined && onMove(sample, engines[e + step]);
  const goSample = (step: number) => names[n + step] !== undefined && onMove(names[n + step], engine);

  useEffect(() => {
    const before = document.activeElement as HTMLElement | null;
    const overflow = document.body.style.overflow;
    document.body.style.overflow = 'hidden';
    dialog.current?.focus();
    return () => {
      document.body.style.overflow = overflow;
      before?.focus?.();
    };
  }, []);

  const onKey = (ev: React.KeyboardEvent) => {
    if (ev.key === 'Escape') onClose();
    else if (ev.key === 'ArrowLeft') goEngine(-1);
    else if (ev.key === 'ArrowRight') goEngine(1);
    else if (ev.key === 'ArrowUp') goSample(-1);
    else if (ev.key === 'ArrowDown') goSample(1);
    else if (ev.key === 'Tab') {
      // keep the focus inside the dialog
      const inside = Array.from(dialog.current?.querySelectorAll<HTMLElement>(FOCUSABLE) ?? []);
      if (inside.length === 0) return;
      const first = inside[0];
      const last = inside[inside.length - 1];
      if (ev.shiftKey && (document.activeElement === first || document.activeElement === dialog.current)) { ev.preventDefault(); last.focus(); }
      else if (!ev.shiftKey && document.activeElement === last) { ev.preventDefault(); first.focus(); }
    } else return;
    if (ev.key.startsWith('Arrow')) ev.preventDefault();
  };

  return createPortal(
    <div className={styles.backdrop} onClick={onClose}>
      <div ref={dialog} className={styles.dialog} role="dialog" aria-modal="true" aria-label={`${sample}: ${label}`} tabIndex={-1} onKeyDown={onKey} onClick={(ev) => ev.stopPropagation()}>
        <div className={styles.dhead}>
          <span className={styles.dtitle}>{sample}</span>
          <button type="button" className={styles.dbtn} onClick={() => goEngine(-1)} disabled={e <= 0} aria-label="Previous engine">‹</button>
          <button type="button" className={styles.dbtn} onClick={() => goEngine(1)} disabled={e < 0 || e >= engines.length - 1} aria-label="Next engine">›</button>
          {cell?.ok && cell.png && <a className={styles.dlink} href={src} target="_blank" rel="noreferrer">Open the file</a>}
          <button type="button" className={styles.dbtn} onClick={onClose} aria-label="Close">×</button>
        </div>
        <div className={styles.dpic}>
          {cell?.ok && cell.png ? <img src={src} alt={`${label}: ${sample}`} /> : <span className={styles.nopic}>{cell?.error ? 'failed' : 'no render'}</span>}
        </div>
        <div className={styles.dmeta}>
          <Caption engine={engine} cell={cell} />
        </div>
      </div>
    </div>,
    document.body,
  );
}

export default function Gallery() {
  const [query, setQuery] = useState('');
  const [only, setOnly] = useState<'all' | 'differs'>('all');
  const [shown, setShown] = useState(PAGE);
  const end = useRef<HTMLDivElement>(null);
  const [viewing, setViewing] = useState<{sample: string; engine: string} | null>(null);
  const close = useCallback(() => setViewing(null), []);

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

  // The observer is made again after every page, so a screen that is still not full (a tall window, a short list) asks for the next one
  useEffect(() => {
    const el = end.current;
    if (!el || shown >= samples.length) return undefined;
    if (typeof IntersectionObserver === 'undefined') {
      setShown(samples.length);
      return undefined;
    }
    const watcher = new IntersectionObserver(
      (entries) => {
        if (entries.some((e) => e.isIntersecting)) setShown((n) => Math.min(n + PAGE, samples.length));
      },
      {rootMargin: `${AHEAD} 0px`},
    );
    watcher.observe(el);
    return () => watcher.disconnect();
  }, [shown, samples.length]);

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
              <Tile key={e} engine={e} sample={f.name} cell={bench.matrix![f.name]?.[e]} onOpen={() => setViewing({sample: f.name, engine: e})} />
            ))}
          </div>
        </section>
      ))}
      {shown < samples.length && <div ref={end} className={styles.end} aria-hidden="true" />}
      {viewing && <Viewer names={samples.map((f) => f.name)} at={viewing} onMove={(sample, engine) => setViewing({sample, engine})} onClose={close} />}
    </div>
  );
}
