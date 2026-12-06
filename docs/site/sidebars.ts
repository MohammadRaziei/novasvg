import type {SidebarsConfig} from '@docusaurus/plugin-content-docs';

const sidebars: SidebarsConfig = {
  main: [
    'intro',
    'install',
    'quickstart',
    {type: 'category', label: 'Benchmarks', items: ['benchmarks/overview', 'benchmarks/gallery']},
  ],
};

export default sidebars;
