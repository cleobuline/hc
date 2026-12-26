// LES PAGES DE PARTAGE ET CE QUE LISENT LES MOTEURS DE RECHERCHE, tirés de
// index.html par web/construit.sh. Une pile ouverte par « ?stack= » n'a que
// le titre et la vignette de la Home : la page est la même pour toutes, et
// Reddit ou Google n'y voient pas le synthé. minsynth.html est donc la MÊME
// page, qui s'ouvre sur MinSynth, avec son titre, son texte et son image.
//     node pages.js dossier_du_site
// N'y mettre que des piles À NOUS, livrées dans le zip.
const fs = require('fs'), path = require('path');
const site = process.argv[2], ORIGINE = 'https://hc-web.labynet.fr/';
const PAGES = [
  { nom: 'minsynth', pile: 'MinSynth.stack', titre: 'MinSynth: a pocket synth in your browser',
    dit: 'Shape a wave with knobs and sliders, then play it on the keyboard, with a mouse or your fingers. Free, nothing to install.',
    note: 'MinSynth is a small wavetable synth: turn the knobs, watch the wave, play the keyboard. It is a HyperCard-style stack, and its HyperTalk scripts are open: change them.' },
  { nom: 'minidrum', pile: 'MiniDrum.stack', titre: 'MiniDrum: a drum machine in your browser',
    dit: 'Ten pads, sixteen steps, tempo and swing. Tap the pads or use your keyboard. Free, nothing to install.',
    note: 'MiniDrum is a sixteen-step drum machine with ten pads: tap a pad, light its steps, press Play. It is a HyperCard-style stack, and its HyperTalk scripts are open: change them.' },
  { nom: 'alienmusk', pile: 'AlienMusk.stack', titre: 'Alien Musk: an arcade shooter in HyperTalk',
    dit: 'He wants Mars, so the Martians came to him. A side-scrolling shooter and a parody, in your browser. Free, nothing to install.',
    note: 'Alien Musk is a side-scrolling shooter, inspired by a game its author wrote in 6502 assembly on a Commodore 64. A parody, written in HyperTalk: open the scripts and see.' },
];
const base = fs.readFileSync(path.join(site, 'index.html'), 'utf8');
// Un remplacement qui ne trouve rien arrête la construction : sinon une page
// partirait en ligne avec le titre de la Home, sans que rien ne le dise.
function change(s, motif, neuf) {
  if (!motif.test(s)) throw new Error('pages.js : introuvable dans index.html : ' + motif);
  return s.replace(motif, () => neuf);
}
for (const p of PAGES) {
  if (!fs.existsSync(path.join(site, p.pile))) throw new Error('pages.js : pile absente : ' + p.pile);
  const url = ORIGINE + p.nom + '.html', image = ORIGINE + 'partage/' + p.nom + '.png';
  let s = base;
  s = change(s, /<html lang="en">/, `<html lang="en" data-pile="${p.pile}">`);
  s = change(s, /<title>[^<]*<\/title>/, `<title>${p.titre}</title>`);
  s = change(s, /<meta name="description" content="[^"]*">/, `<meta name="description" content="${p.dit}">`);
  s = change(s, /<link rel="canonical" href="[^"]*">/, `<link rel="canonical" href="${url}">`);
  s = change(s, /<meta property="og:url" content="[^"]*">/, `<meta property="og:url" content="${url}">`);
  s = change(s, /<meta property="og:title" content="[^"]*">/, `<meta property="og:title" content="${p.titre}">`);
  s = change(s, /<meta property="og:description" content="[^"]*">/, `<meta property="og:description" content="${p.dit}">`);
  s = change(s, /<meta property="og:image" content="[^"]*">/, `<meta property="og:image" content="${image}">`);
  s = change(s, /<script type="application\/ld\+json">[\s\S]*?<\/script>\n/, '');
  s = change(s, /<p class="note">A HyperCard stack running/, `<p class="note">${p.note}</p>\n  <p class="note">A HyperCard stack running`);
  fs.writeFileSync(path.join(site, p.nom + '.html'), s);
}
fs.mkdirSync(path.join(site, 'partage'), { recursive: true });
for (const n of ['hc-web', ...PAGES.map(p => p.nom)])
  fs.copyFileSync(path.join(__dirname, n + '.png'), path.join(site, 'partage', n + '.png'));
fs.copyFileSync(path.join(__dirname, 'apple-touch-icon.png'), path.join(site, 'apple-touch-icon.png'));
fs.copyFileSync(path.join(__dirname, '../../HC/AppIcon.iconset/icon_128x128.png'), path.join(site, 'favicon.png'));
fs.writeFileSync(path.join(site, 'robots.txt'), `User-agent: *\nAllow: /\n\nSitemap: ${ORIGINE}sitemap.xml\n`);
fs.writeFileSync(path.join(site, 'sitemap.xml'), '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
  + ['', ...PAGES.map(p => p.nom + '.html')].map(u => `  <url><loc>${ORIGINE}${u}</loc></url>\n`).join('') + '</urlset>\n');
