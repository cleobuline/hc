// LES VIGNETTES DE PARTAGE, 1200 × 630 : l'image que montrent Reddit,
// Facebook et les autres sous un lien vers HC-Web. De vraies fenêtres de la
// page construite, sur la trame grise du bureau de System 7. À relancer
// quand la Home change d'allure (web/construit.sh d'abord) :
//     node web/partage/vignettes.js
const { serveur } = require('../essais/banc'), { chromium } = require('playwright'), fs = require('fs'), path = require('path');
const oiseau = 'data:image/png;base64,' + fs.readFileSync(path.join(__dirname, '../../HC/AppIcon.iconset/icon_256x256.png')).toString('base64');
// nom du fichier, grand titre, ligne du dessous, les piles montrées
const VIGNETTES = [
  ['hc-web', 'HC-Web', 'HyperCard<br>in your browser', ['MinSynth', 'Home']],
  ['minsynth', 'MinSynth', 'A pocket synth<br>in HyperTalk', ['MinSynth']],
  ['minidrum', 'MiniDrum', 'A drum machine<br>in HyperTalk', ['MiniDrum']],
  ['alienmusk', 'Alien Musk', 'An arcade shooter<br>in HyperTalk', ['AlienMusk']],
];
(async () => {
  const s = await serveur(), b = await chromium.launch(), vues = {};
  await Promise.all([...new Set(VIGNETTES.flatMap(v => v[3]))].map(async n => {
    const p = await b.newPage({ viewport: { width: 1100, height: 900 }, deviceScaleFactor: 2 });
    await p.goto(`http://127.0.0.1:${s.address().port}/?stack=${n}.stack`);
    await p.waitForSelector('#carte .part'); await p.waitForTimeout(1500);
    if (await p.locator('#invite').isVisible()) { await p.click('#invite-ok'); await p.waitForTimeout(1500); }
    // Alien Musk se montre en pleine partie, sinon le ciel est vide.
    if (n === 'AlienMusk') { await p.getByText('New game').click(); await p.waitForTimeout(7000); }
    vues[n] = 'data:image/png;base64,' + (await p.locator('.fenetre:has(> #carte)').screenshot()).toString('base64');
  }));
  for (const [nom, titre, ligne, piles] of VIGNETTES) {
    const p = await b.newPage({ viewport: { width: 1200, height: 630 } });
    await p.setContent(`<style>
      body { margin: 0; height: 630px; position: relative; overflow: hidden; font-family: Chicago, "Liberation Sans", Arial, sans-serif;
             background: conic-gradient(#a9a9a9 25%, #c4c4c4 0 50%, #a9a9a9 0 75%, #c4c4c4 0) 0 0 / 4px 4px; }
      .mot { position: absolute; left: 44px; top: 70px; width: 372px; height: 490px; box-sizing: border-box; padding: 34px 30px;
             background: #fff; border: 2px solid #000; box-shadow: 5px 5px 0 #000; }
      .mot img { width: 118px; display: block; margin: 0 0 26px -12px; }
      h1 { font-size: ${titre.length > 8 ? 58 : 66}px; margin: 0 0 18px; letter-spacing: -1.5px; white-space: nowrap; }
      p { font-size: 34px; line-height: 1.25; margin: 0; }
      .pied { position: absolute; bottom: 30px; font-size: 23px; color: #444; }
      .vue { position: absolute; box-shadow: 5px 5px 0 #0008; }
    </style><div class="mot"><img src="${oiseau}"><h1>${titre}</h1><p>${ligne}</p><div class="pied">hc-web.labynet.fr</div></div>` +
    (piles.length > 1
      ? `<img class="vue" src="${vues[piles[0]]}" style="width:560px;left:616px;top:34px"><img class="vue" src="${vues[piles[1]]}" style="width:560px;left:452px;top:196px">`
      : `<img class="vue" id="seule" src="${vues[piles[0]]}" style="max-width:710px;max-height:560px;left:808px;top:315px;transform:translate(-50%,-50%)">`));
    await p.waitForTimeout(300);
    await p.screenshot({ path: path.join(__dirname, nom + '.png') });
  }
  // L'oiseau de HC, pour l'onglet et l'écran d'accueil des téléphones
  // (fond blanc : iOS noircit la transparence).
  const p = await b.newPage({ viewport: { width: 180, height: 180 } });
  await p.setContent(`<body style="margin:0;background:#fff"><img src="${oiseau}" style="width:180px;display:block">`);
  await p.waitForTimeout(200);
  await p.screenshot({ path: path.join(__dirname, 'apple-touch-icon.png') });
  await b.close(); s.close();
})();
