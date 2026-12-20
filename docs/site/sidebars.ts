import type {SidebarsConfig} from '@docusaurus/plugin-content-docs';

const sidebars: SidebarsConfig = {
  main: [
    'intro',
    'install',
    'quickstart',
    'edit',
    'pdf',
    'fonts',
    'image',
    'cli',
    'architecture',
    'parser',
    {type: 'category', label: 'Benchmarks', items: ['benchmarks/overview', 'benchmarks/gallery']},
  ],
};

export default sidebars;
