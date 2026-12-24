// LES ADRESSES COURTES, « ?demo », idée de l'utilisatrice, le 24 décembre.
const { serveur } = require('./banc'), { chromium } = require('playwright');
const CAS = [['', 'Home'], ['?tetris', 'Tetris'], ['?TETRIS', 'Tetris'], ['?stack=Tetris.stack', 'Tetris'], ['?stack=pendu', 'Pendu'],
  ['?AlienMusk', 'Alien Musk|AlienMusk'], ['?alien-musk', 'Alien Musk|AlienMusk'], ['?drawings', 'Dessins'],
  ['?music&utm_source=x', 'Music'], ['?fbclid=abc', 'Home'], ['?nexistepas', 'Home', 'Stack not found: nexistepas.stack']];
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
  await b.close(); s.close(); console.log(`adresses : ${CAS.length - mal} justes, ${mal} faux`); process.exitCode = mal ? 1 : 0;
})();
