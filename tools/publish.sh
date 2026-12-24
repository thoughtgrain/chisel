#!/bin/sh
# Publish the site: the homepage, the docs (/spec/), the playable build (/play/) and the
# screen reader page (/listen/), from what's on main. Build first: make web, and npm run build in site/.
set -eu
cd "$(dirname -- "$0")/.."
[ "$(git branch --show-current)" = main ] && [ -z "$(git status --porcelain)" ] || { echo "commit everything on main first" >&2; exit 1; }
[ -f site/dist/index.html ] && [ -f firmware/build/web/magpie.wasm ] || { echo "nothing built" >&2; exit 1; }
git checkout -q gh-pages
trap 'git checkout -q main' EXIT
git merge -q --no-edit main
rm -rf spec play listen
cp -r site/dist spec
mkdir play listen
cp firmware/build/web/index.html firmware/build/web/magpie.wasm firmware/build/web/wasi.js play/
cp firmware/web/listen/index.html listen/
# A browser that kept a page from before the new name still asks for these.
sed 's/"magpie":/"chisel":/; s/"shiftMagpie":/"shiftChisel":/' docs/data/magpie-map.json > docs/data/chisel-map.json
cp play/magpie.wasm play/chisel.wasm
chmod 644 play/* listen/*
# A new address for the script, the styles and the magpie whenever they change, so a saved copy is
# never used with a newer page.
for f in assets/app.js assets/styles.css; do
  sed -i "s#$f?v=[0-9a-z.]*#$f?v=$(sha256sum "$f" | cut -c1-10)#" index.html
done
bird=$(sha256sum assets/magpie.svg | cut -c1-10)
sed -i "s#assets/magpie.svg[^\"]*#assets/magpie.svg?v=$bird#g" index.html
find spec -name '*.html' -exec sed -i "s#spec/favicon.svg[^\"]*#spec/favicon.svg?v=$bird#g" {} +
git add -A
git commit -qm "Publish: ${1:-the site}"
git push -q origin gh-pages
git log -1 --format='%h %s'
