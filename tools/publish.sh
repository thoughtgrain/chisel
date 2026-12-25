#!/bin/sh
# Publish the site: the homepage, the docs (/spec/), the playable build (/play/) and the
# screen reader page (/listen/), from what's on main. Build first: make web, and npm run build in site/.
set -eu
cd "$(dirname -- "$0")/.."
[ "$(git branch --show-current)" = main ] && [ -z "$(git status --porcelain)" ] || { echo "commit everything on main first" >&2; exit 1; }
[ -f site/dist/index.html ] && [ -f firmware/build/web/magpie.wasm ] || { echo "nothing built" >&2; exit 1; }
node firmware/web/check.js firmware/build/web || { echo "the browser version doesn't work: not publishing" >&2; exit 1; }
git checkout -q gh-pages
trap 'git checkout -q main' EXIT
git merge -q --no-edit -X theirs main  # the only difference is the ?v= addresses, made again below
rm -rf spec play listen
cp -r site/dist spec
mkdir play listen
cp firmware/build/web/index.html firmware/build/web/magpie.wasm firmware/build/web/wasi.js play/
cp firmware/web/listen/index.html listen/
rm -f docs/data/chisel-map.json  # from before the new name
chmod 644 play/* listen/*
# A new address for the script, the styles and the magpie whenever they change, so a saved copy is
# never used with a newer page.
for f in assets/app.js assets/styles.css; do
  sed -i "s#$f?v=[0-9a-z.]*#$f?v=$(sha256sum "$f" | cut -c1-10)#" index.html
done
bird=$(sha256sum assets/magpie.svg | cut -c1-10)
sed -i "s#assets/magpie.svg[^\"]*#assets/magpie.svg?v=$bird#g" index.html
for f in wasi.js magpie.wasm; do  # the page and the program have to match, so an old copy of one is never used with the other
  sed -i "s#\(['\"]\)$f[^'\"]*\1#\1$f?v=$(sha256sum "play/$f" | cut -c1-10)\1#" play/index.html
done
find spec -name '*.html' -exec sed -i "s#spec/favicon.svg[^\"]*#spec/favicon.svg?v=$bird#g" {} +
git add -A
git diff --cached --quiet || git commit -qm "Publish: ${1:-the site}"  # the merge alone may have been all of it
git push -q origin gh-pages
git log -1 --format='%h %s'
