// Copies the spec in ../docs into Starlight's content folder, so docs/ stays the
// single source and the docs site never drifts from it.
//
// For each docs/*.md:
//   - the first "# NN · Title" heading becomes frontmatter (title + sidebar order)
//   - links between chapters (02-hardware.md#x) become site routes (/magpie/spec/02-hardware/#x)
//   - links to data/ point at the copy the walkthrough site already serves
//   - images and audio are copied into public/ and relinked; audio gets a player
//   - any other relative link goes to the file on GitHub
//   - ```mermaid blocks are rendered to SVG with the Mermaid CLI, once for each
//     theme, and swapped for <img> tags that the theme CSS shows or hides
//
// Writes src/content/docs/*.md and src/sidebar.json (read by astro.config.mjs).

import { readFileSync, writeFileSync, readdirSync, mkdirSync, rmSync, copyFileSync, existsSync } from 'node:fs';
import { join, dirname, basename } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';
import { tmpdir } from 'node:os';

const here = dirname(fileURLToPath(import.meta.url));
const SITE = join(here, '..');
const DOCS = join(SITE, '..', 'docs');
const OUT = join(SITE, 'src', 'content', 'docs');
const PUB = join(SITE, 'public');
const BASE = '/magpie/spec';
const DATA_URL = '/magpie/docs/data';
const REPO = 'https://github.com/thoughtgrain/magpie/blob/main';

// Monochrome Mermaid themes that match the site's two greys.
const MERMAID_THEMES = {
  dark: { background: 'transparent', primaryColor: '#313131', primaryTextColor: '#E8E8E8', primaryBorderColor: '#8A8A8A', lineColor: '#C4C4C4', textColor: '#E8E8E8', fontFamily: 'Instrument Sans, Arial, sans-serif', fontSize: '15px' },
  light: { background: 'transparent', primaryColor: '#E2E2E2', primaryTextColor: '#1F1F1F', primaryBorderColor: '#5C5C5C', lineColor: '#3D3D3D', textColor: '#1F1F1F', fontFamily: 'Instrument Sans, Arial, sans-serif', fontSize: '15px' },
};

function fail(msg) {
  console.error('sync-docs: ' + msg);
  process.exit(1);
}

function slugOf(file) {
  return file === 'README.md' ? '' : basename(file, '.md');
}

// No highlighter knows MAGPIE's own language, so its files are shown as plain text.
const plainModules = (md) => md.replace(/^```(syn|efx|drm)$/gm, '```text');

function rewriteLinks(md) {
  // Leave absolute URLs, in-page anchors and mailto alone.
  return md.replace(/\]\((?!https?:|#|mailto:)([^)\s]+)\)/g, (all, target) => {
    const [path, hash = ''] = target.split('#');
    const anchor = hash ? '#' + hash : '';
    if (/^\d\d-[\w-]+\.md$/.test(path) || path === 'sources.md') return `](${BASE}/${basename(path, '.md')}/${anchor})`;
    if (path === 'README.md') return `](${BASE}/${anchor})`;
    if (path.startsWith('data/')) return `](${DATA_URL}/${path.slice(5)}${anchor})`;
    if (path.startsWith('img/')) {
      const src = join(DOCS, path);
      if (!existsSync(src)) fail('missing image ' + path);
      mkdirSync(join(PUB, 'img'), { recursive: true });
      copyFileSync(src, join(PUB, 'img', basename(path)));
      return `](${BASE}/img/${basename(path)}${anchor})`;
    }
    if (path.startsWith('audio/')) {
      const src = join(DOCS, path);
      if (!existsSync(src)) fail('missing audio ' + path);
      mkdirSync(join(PUB, 'audio'), { recursive: true });
      copyFileSync(src, join(PUB, 'audio', basename(path)));
      return `](${BASE}/audio/${basename(path)})`;
    }
    if (path.startsWith('video/')) {
      mkdirSync(join(PUB, 'video'), { recursive: true });
      for (const f of [path, path.replace('.mp4', '.jpg')]) {
        if (!existsSync(join(DOCS, f))) fail('missing video ' + f);
        copyFileSync(join(DOCS, f), join(PUB, 'video', basename(f)));
      }
      return `](${BASE}/video/${basename(path)})`;
    }
    const resolved = path.startsWith('../') ? path.slice(3) : 'docs/' + path;
    return `](${REPO}/${resolved}${anchor})`;
  });
}

// A link to a recording on a line of its own is a player here. GitHub shows the link.
const players = (md) => md.replace(/^\[([^\]]+)\]\((\/magpie\/spec\/audio\/[^)]+)\)$/gm, (all, name, url) =>
  `<figure class="listen"><figcaption>${name}</figcaption><audio controls preload="none" src="${url}" aria-label="${name}"></audio></figure>`);

// The same for a video, with its transcript and audio description, from the .md beside it, folded up underneath.
const films = (md) => md.replace(/^\[Watch: ([^\]]+)\]\(\/magpie\/spec\/video\/([^)]+)\.mp4\)$/gm, (all, name, id) => {
  const words = readFileSync(join(DOCS, 'video', id + '.md'), 'utf8').replace(/^# .+\n/, '').trim();
  const src = `${BASE}/video/${id}`;
  return `<figure class="watch"><figcaption>${name}</figcaption><video controls playsinline preload="none" poster="${src}.jpg" width="1920" height="1080" aria-label="${name}"><source src="${src}.mp4" type="video/mp4"><a href="${src}.mp4">Download the video</a></video></figure>\n\n<details class="words">\n<summary>Transcript and audio description: ${name.replace(/, [\d:]+$/, "")}</summary>\n\n${words}\n\n</details>`;
});

copyFileSync(join(DOCS, '../assets/magpie.svg'), join(PUB, 'favicon.svg'));

let diagramCount = 0;
function renderMermaid(md, slug) {
  return md.replace(/```mermaid\n([\s\S]*?)```/g, (all, src) => {
    const n = ++diagramCount;
    const tmp = join(tmpdir(), `magpie-mmd-${process.pid}-${n}`);
    mkdirSync(tmp, { recursive: true });
    writeFileSync(join(tmp, 'in.mmd'), src);
    const imgs = [];
    for (const [theme, vars] of Object.entries(MERMAID_THEMES)) {
      writeFileSync(join(tmp, 'cfg.json'), JSON.stringify({ theme: 'base', themeVariables: vars, flowchart: { htmlLabels: false } }));
      const name = `${slug || 'index'}-${n}-${theme}.svg`;
      mkdirSync(join(PUB, 'diagrams'), { recursive: true });
      try {
        execFileSync('mmdc', ['-i', join(tmp, 'in.mmd'), '-o', join(PUB, 'diagrams', name), '-c', join(tmp, 'cfg.json'), '-b', 'transparent'], { stdio: 'pipe' });
      } catch (e) {
        fail(`mermaid failed in ${slug}: ${e.stderr || e.message}`);
      }
      imgs.push(`<img class="mm mm-${theme}" src="${BASE}/diagrams/${name}" alt="">`);
    }
    // The diagram restates the text around it, so the source goes in a <details>
    // for screen readers and anyone who wants to copy it.
    return `<figure class="mm-fig" role="group" aria-label="Diagram">\n${imgs.join('\n')}\n<details><summary>Diagram source</summary>\n\n\`\`\`text\n${src}\`\`\`\n\n</details>\n</figure>\n`;
  });
}

if (!existsSync(DOCS)) fail('no docs folder at ' + DOCS);
rmSync(OUT, { recursive: true, force: true });
rmSync(join(PUB, 'diagrams'), { recursive: true, force: true });
mkdirSync(OUT, { recursive: true });

const files = readdirSync(DOCS).filter((f) => f.endsWith('.md')).sort();
const sidebar = [];
for (const file of files) {
  const raw = readFileSync(join(DOCS, file), 'utf8');
  const m = raw.match(/^# (.+)\n/);
  if (!m) fail(`${file} has no "# Title" on its first line`);
  const full = m[1].trim();
  const num = (full.match(/^(\d\d) · /) || [])[1];
  const title = num ? full.replace(/^\d\d · /, '') : full;
  const slug = slugOf(file);
  let body = raw.slice(m[0].length);
  body = renderMermaid(films(players(rewriteLinks(plainModules(body)))), slug);
  const order = slug === '' ? -1 : num ? Number(num) : 99;  // the overview first, then 00 onward
  const fm = ['---', `title: ${JSON.stringify(slug === '' ? 'MAGPIE spec' : title)}`, `sidebar:`, `  order: ${order}`];
  if (num) fm.push(`  label: ${JSON.stringify(num + ' ' + title)}`);
  fm.push(`editUrl: ${JSON.stringify(`${REPO}/docs/${file}`)}`, '---', '');
  writeFileSync(join(OUT, slug === '' ? 'index.md' : file), fm.join('\n') + body);
  sidebar.push({ slug, order, label: slug === '' ? 'Overview' : num ? `${num} ${title}` : title });
}
sidebar.sort((a, b) => a.order - b.order);
writeFileSync(join(SITE, 'src', 'sidebar.json'), JSON.stringify(sidebar.map(({ slug, label }) => ({ slug: slug || 'index', label })), null, 2));
console.log(`sync-docs: ${files.length} pages, ${diagramCount} diagrams`);
