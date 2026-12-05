import React, {useState} from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import {Highlight, themes} from 'prism-react-renderer';
import languages from '@site/languages.json';
import snippets from '@site/src/generated/snippets.json';
import {useLang} from '@site/src/components/LangContext';
import styles from './index.module.css';

type Entry = {code: string; path: string; url: string};
const data = snippets as unknown as Record<string, {files: Record<string, Record<string, Entry>>}>;
const theme = {...themes.vsDark, plain: {...themes.vsDark.plain, backgroundColor: 'transparent', color: '#d7dde4'}};

function Install() {
  const [done, setDone] = useState(false);
  const copy = () => {
    navigator.clipboard?.writeText('pip install novasvg').then(() => {
      setDone(true);
      setTimeout(() => setDone(false), 1600);
    });
  };
  return (
    <button type="button" className={styles.install} onClick={copy} aria-label="Copy pip install novasvg">
      <span className={styles.prompt}>$</span> pip install novasvg
      <span className={styles.copy}>{done ? 'Copied' : 'Copy'}</span>
    </button>
  );
}

function CodeWindow() {
  const {lang, setLang} = useLang();
  const entry = data.quickstart?.files.main?.[lang] ?? data.quickstart?.files.main?.[languages[0].id];
  const known = languages.find((l) => l.id === lang) ?? languages[0];
  return (
    <div className={styles.window}>
      <div className={styles.bar}>
        <div role="tablist" aria-label="Language" className={styles.tabs}>
          {languages.map((l) => (
            <button key={l.id} type="button" role="tab" aria-selected={lang === l.id} className={styles.tab} onClick={() => setLang(l.id)}>
              {l.label}
            </button>
          ))}
        </div>
        <span className={styles.file}>{entry?.path.split('/').pop()}</span>
      </div>
      <Highlight theme={theme} code={(entry?.code ?? '').trimEnd().replace(/\n{3,}/g, '\n\n')} language={known.prism ?? 'python'}>
        {({tokens, getLineProps, getTokenProps}) => (
          <pre className={styles.code}>
            {tokens.map((line, i) => (
              <div key={i} {...getLineProps({line})}>
                {line.map((token, k) => (
                  <span key={k} {...getTokenProps({token})} />
                ))}
              </div>
            ))}
          </pre>
        )}
      </Highlight>
      <div className={styles.reply}>
        <span className={styles.replyIn}>$ ls out</span>
        <span className={styles.replyOut}>nova.png  nova.jpg</span>
      </div>
    </div>
  );
}

const facts = [
  {title: 'One small dependency', text: 'novasvg is built on libstb, which does the image encoding and the fonts, and has no other dependency. NumPy and Pillow are optional extras, and the C++ library builds from source with CMake.', to: '/docs/install', cta: 'Install'},
  {title: 'Command line, Python and C++', text: 'The same document model in all three: load an SVG, query it with CSS selectors, change an attribute, render it as often as you like.', to: '/docs/quickstart', cta: 'Quick start'},
  {title: 'PNG, JPEG, BMP, TGA and PDF', text: 'Bitmaps in four formats, and a one-page vector PDF at the size of the SVG, with masks kept as vectors and text you can select.', to: '/docs/quickstart', cta: 'Render a file'},
  {title: 'Measured against the others', text: 'Rendering time and picture quality against resvg, lunasvg, thorvg, nanosvg, cairosvg and Chromium, on the same corpus.', to: 'https://mohammadraziei.github.io/novasvg/benchmarks', cta: 'See the numbers'},
];

export default function Home() {
  return (
    <Layout title="SVG rendering for C++, Python and the command line" description="Render SVG to PNG, JPEG, BMP, TGA and PDF from C++, Python and the command line, with CSS selectors, editing and text.">
      <header className={styles.hero}>
        <div className={styles.heroText}>
          <h1>SVG rendering, in one small library.</h1>
          <p>novasvg renders SVG to PNG, JPEG, BMP, TGA and PDF from C++, Python and the command line, and lets you query and edit the document first. Nothing has to be installed on the system first.</p>
          <div className={styles.actions}>
            <Link className={styles.primary} to="/docs/install">Get started</Link>
            <Link className={styles.secondary} to="/docs/">Read the docs</Link>
          </div>
          <Install />
        </div>
        <CodeWindow />
      </header>

      <main className={styles.facts}>
        {facts.map((f) => (
          <section key={f.title} className={styles.fact}>
            <h2>{f.title}</h2>
            <p>{f.text}</p>
            <Link to={f.to}>{f.cta}</Link>
          </section>
        ))}
      </main>

      <footer className={styles.close}>
        <p>MIT licensed, built in the open.</p>
        <Link to="https://github.com/mohammadraziei/novasvg">Star it or open an issue on GitHub</Link>
      </footer>
    </Layout>
  );
}
