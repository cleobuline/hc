// L'ADRESSE D'UNE PILE, « ?stack=demo.stack », à donner aux gens. Un nom
// introuvable plantait la page en silence, jusqu'au 24 décembre.
const { serveur } = require('./banc'), { chromium } = require('playwright');
const CAS = [['', 'Home'], ['?stack=Tetris.stack', 'Tetris'], ['?stack=tetris.stack', 'Tetris'], ['?fbclid=abc', 'Home'],
  ['?stack=minsynth.stack', 'MinSynth'], ['?stack=minidrum.stack', 'MiniDrum'], ['?stack=ALIENMUSK.stack', 'Alien ?Musk'], ['?stack=alienmusk', 'Alien ?Musk'],
  // Les pages de partage s'ouvrent sur leur pile, et « ?stack= » y gagne.
  ['minsynth.html', 'MinSynth'], ['minidrum.html', 'MiniDrum'], ['alienmusk.html', 'Alien ?Musk'], ['minsynth.html?stack=Tetris.stack', 'Tetris'],
  ['?stack=nexistepas.stack', 'Home', 'Stack not found: nexistepas.stack']];
(async () => {
  const s = await serveur(), b = await chromium.launch(); let mal = 0;
  await Promise.all(CAS.map(async ([q, attendu, mot]) => {
    const p = await b.newPage();
    await p.goto(`http://127.0.0.1:${s.address().port}/${q}`);
    await p.waitForFunction(() => document.querySelector('#carte .part'), null, { timeout: 8000 }).catch(() => 0);
    await p.waitForTimeout(500);
    const nom = (await p.textContent('#nom')).trim(), dit = await p.textContent('#msg');
    const ok = new RegExp('^(' + attendu + ')').test(nom) && (!mot || dit.includes(mot));
    if (!ok) { mal++; console.log('MAL ', q, ':', nom, '|', dit); }
  }));
  // Chaque page de partage a SON titre et SA vignette, qui existe.
  { const lu = u => fetch(`http://127.0.0.1:${s.address().port}/${u}`).then(r => r.ok ? r.text() : ''), vus = new Set();
    const PAGES = ['', 'minsynth.html', 'minidrum.html', 'alienmusk.html'], plan = await lu('sitemap.xml');
    for (const u of PAGES) {
      const h = await lu(u), un = m => (h.match(m) || [])[1], adresse = 'https://hc-web.labynet.fr/' + u;
      const titre = un(/<title>([^<]*)/), img = un(/og:image" content="https:\/\/hc-web.labynet.fr\/([^"]*)/);
      vus.add(titre).add(img);
      if (un(/canonical" href="([^"]*)/) !== adresse || un(/og:url" content="([^"]*)/) !== adresse || un(/og:title" content="([^"]*)/) !== titre
          || !plan.includes(`<loc>${adresse}</loc>`) || !await lu(img)) { mal++; console.log('MAL  partage :', u, titre, img); } }
    if (vus.size !== 2 * PAGES.length) { mal++; console.log('MAL  partage : titres ou vignettes en double', [...vus]); } }
  // Une pile qui joue en s'ouvrant demande un clic, et son openStack attend.
  { const p = await b.newPage(), fs = require('fs'), path = require('path');
    const src = fs.readFileSync(path.join(process.env.HC_SITE || path.join(__dirname, '../.travail/site'), 'Tetris.stack'), 'utf8');
    await p.route('**/Sonne.stack', r => r.fulfill({ body: src.replace(/end stack/, 'script\n| on openStack\n|   play "boing" "c4q"\n|   put "OUVERTE" into msg\n| end openStack\nend script\nend stack') }));
    await p.goto(`http://127.0.0.1:${s.address().port}/?stack=Sonne.stack`); await p.waitForTimeout(1500);
    const avant = await p.locator('#invite').isVisible() && await p.inputValue('#boite') !== 'OUVERTE';
    if (avant) await p.click('#invite-ok');
    await p.waitForTimeout(700);
    const apres = await p.inputValue('#boite') === 'OUVERTE' && !await p.locator('#invite').isVisible();
    if (!avant || !apres) { mal++; console.log('MAL  la pile qui joue :', avant, apres, await p.inputValue('#boite')); } }
  await b.close(); s.close(); console.log(`adresses : ${CAS.length + 6 - mal} justes, ${mal} faux`); process.exitCode = mal ? 1 : 0;
})();
