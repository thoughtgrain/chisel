// MAGPIE docs: the spec in ../docs, published with Starlight at /magpie/spec/.
// scripts/sync-docs.mjs copies the markdown in and writes src/sidebar.json first.
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';
import { readFileSync } from 'node:fs';

const chapters = JSON.parse(readFileSync(new URL('./src/sidebar.json', import.meta.url), 'utf8'));

export default defineConfig({
  site: 'https://thoughtgrain.github.io',
  base: '/magpie/spec',
  trailingSlash: 'always',
  integrations: [
    starlight({
      title: 'MAGPIE',
      favicon: '/favicon.svg',
      description: 'The MAGPIE design spec: a sculpting synth and sampler firmware concept for the Akai MPC Sample, inspired with love for the Torso S-4.',
      social: [{ icon: 'github', label: 'GitHub', href: 'https://github.com/thoughtgrain/magpie' }],
      customCss: [
        '@fontsource-variable/instrument-sans',
        '@fontsource/jetbrains-mono/400.css',
        '@fontsource/jetbrains-mono/600.css',
        './src/styles/torso.css',
      ],
      components: {
        ThemeProvider: './src/components/ThemeProvider.astro',
        ThemeSelect: './src/components/ThemeSelect.astro',
      },
      sidebar: [
        { label: 'Walkthrough site', link: 'https://thoughtgrain.github.io/magpie/' },
        { label: 'Spec', items: chapters },
      ],
      lastUpdated: false,
      pagination: true,
    }),
  ],
});
