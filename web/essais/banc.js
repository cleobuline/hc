// LE BANC D'ESSAI DE HC-WEB : un petit serveur, Chromium, et de vrais gestes.
//
// Chaque essai ouvre Dessins.stack (la nôtre, faite par construit.sh), fait ce
// que ferait une main — cliquer, tirer, taper —, et dit « ok » ou « MAL ». Les
// fonctions de la page ne sont pas appelées : ce qu'on juge, c'est ce que le
// visiteur obtient.
const http = require('http'), fs = require('fs'), path = require('path');
const { chromium } = require('playwright');
const SITE = process.env.HC_SITE || path.join(__dirname, '..', '.travail', 'site');
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };

exports.serveur = () => new Promise(ok => {
  const s = http.createServer((q, r) => {
    const f = path.join(SITE, decodeURIComponent(q.url.split('?')[0]).replace(/^\/$/, '/index.html'));
    fs.readFile(f, (e, d) => {
      if (e) { r.writeHead(404); r.end(); return; }
      r.writeHead(200, { 'Content-Type': TYPES[path.extname(f)] || 'application/octet-stream' }); r.end(d);
    });
  });
  s.listen(0, '127.0.0.1', () => ok(s));       // un port libre : les suites tournent côte à côte
});

// essais : [[nom, async (o, dit) => …], …]. Chacun part d'une page neuve.
exports.lance = async (titre, essais) => {
  const s = await exports.serveur(), b = await chromium.launch();
  let mal = 0, n = 0;
  await Promise.all([0, 1, 2].map(async () => {       // trois pages à la fois
    for (;;) {
      const e = essais.shift();
      if (!e) return;
      const ctx = await b.newContext({ viewport: { width: 1280, height: 800 } }), p = await ctx.newPage();
      p.setDefaultTimeout(5000);
      const fautes = [], dit = (quoi, juste, detail) => { n++; if (!juste) { mal++; fautes.push(quoi + (detail === undefined ? '' : ' : ' + detail)); } };
      p.on('pageerror', x => dit('erreur dans la page', false, x.message));
      try {
        await p.goto(`http://127.0.0.1:${s.address().port}/?stack=Dessins.stack`);
        await p.waitForFunction(() => document.querySelector('#carte .part'));
        await p.waitForTimeout(300);
        await e[1](outils(p), dit);
      } catch (x) { dit('interrompu', false, x.message.split('\n')[0]); }
      console.log((fautes.length ? 'MAL ' : 'ok  ') + e[0] + fautes.map(f => '\n       ' + f).join(''));
      await ctx.close();
    }
  }));
  await b.close(); s.close();
  console.log(`${titre} : ${n - mal} justes, ${mal} faux`);
  process.exitCode = mal ? 1 : 0;
};

function outils(p) {
  const o = { p };
  o.dors = n => p.waitForTimeout(n);
  // Une ligne d'HyperTalk, tapée dans la boîte de message ; rend ce qu'elle affiche.
  o.fais = async l => { await p.fill('#boite', l); await p.press('#boite', 'Enter'); await o.dors(90); return p.inputValue('#boite'); };
  o.lache = () => p.evaluate(() => document.activeElement && document.activeElement.blur());
  o.touche = async k => { await p.keyboard.press(k); await o.dors(90); };
  o.menu = async (m, a) => {
    await p.locator('#barre .menu', { hasText: new RegExp('^' + m) }).first().click();
    await p.locator('#barre .ouvert .article', { hasText: new RegExp('^' + a) }).first().click();
    await o.dors(150);
  };
  // L'article est-il gris ? (le menu s'ouvre, puis se referme)
  o.gris = async (m, a) => {
    await p.locator('#barre .menu', { hasText: new RegExp('^' + m) }).first().click();
    const g = await p.locator('#barre .ouvert .article', { hasText: new RegExp('^' + a) }).first().evaluate(e => /gris/.test(e.className));
    await p.keyboard.press('Escape');
    return g;
  };
  o.outil = () => p.evaluate(() => { const e = document.querySelector('#palette .outils .choisi'); return e ? e.dataset.outil : ''; });
  // Sur la carte, en points de la carte.
  const abs = async (x, y) => { const r = await p.locator('#carte').boundingBox(); return [r.x + x, r.y + y]; };
  o.clique = async (x, y) => { await p.mouse.click(...await abs(x, y)); await o.dors(90); };
  o.tire = async (...pts) => {
    await p.mouse.move(...await abs(...pts[0])); await p.mouse.down();
    for (const q of pts.slice(1)) { await p.mouse.move(...await abs(...q), { steps: 5 }); await o.dors(60); }
    await p.mouse.up(); await o.dors(90);
  };
  // La peinture : empreinte, nombre de points peints, un point, nombre de couleurs.
  const lit = f => p.evaluate(`(() => { const c = [...document.querySelectorAll('#carte canvas.peinture')].filter(c => c.id !== 'apercu').pop();
    if (!c) return null; const W = c.width, d = c.getContext('2d').getImageData(0, 0, W, c.height).data; ${f} })()`);
  o.empreinte = () => lit('let h = 7; for (let i = 0; i < d.length; i++) h = (h * 31 + d[i]) | 0; return h;');
  o.points = () => lit('let n = 0; for (let i = 3; i < d.length; i += 4) if (d[i]) n++; return n;');
  o.demiTeintes = () => lit('let n = 0; for (let i = 3; i < d.length; i += 4) if (d[i] && d[i] < 255) n++; return n;');
  o.point = (x, y) => lit(`const i = (${y} * W + ${x}) * 4; return d[i + 3];`);
  o.couleurs = () => lit('const v = new Set(); for (let i = 0; i < d.length; i += 4) if (d[i + 3]) v.add(d[i] << 16 | d[i + 1] << 8 | d[i + 2]); return v.size;');
  o.flotte = () => p.evaluate(() => { const c = document.getElementById('apercu'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let n = 0; for (let i = 3; i < d.length; i += 4) if (d[i]) n++; return n; });
  // Ce que l'ÉCRAN montre d'un morceau de la carte : [points blancs, points noirs].
  o.ecran = async (x, y, w, h) => {
    const r = await p.locator('#carte').boundingBox(), img = (await p.screenshot({ clip: { x: r.x + x, y: r.y + y, width: w, height: h } })).toString('base64');
    return p.evaluate(async b => {
      const i = new Image(); i.src = 'data:image/png;base64,' + b; await i.decode();
      const c = document.createElement('canvas'); c.width = i.width; c.height = i.height;
      const t = c.getContext('2d'); t.drawImage(i, 0, 0);
      const d = t.getImageData(0, 0, c.width, c.height).data;
      let bl = 0, no = 0;
      for (let k = 0; k < d.length; k += 4) { if (d[k] > 200) bl++; if (d[k] < 60) no++; }
      return [bl, no];
    }, img);
  };
  // Un champ neuf, ouvert en saisie, avec ce texte dedans.
  o.champ = async texte => {
    await o.fais('doMenu "New Field"');
    await o.fais(`put "${texte}" into last card field`);
    await o.fais('choose browse tool');
    const c = await p.evaluate(() => { const l = [...document.querySelectorAll('#carte .champ')], r = l[l.length - 1].getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]; });
    await p.mouse.click(...c); await o.dors(200);
  };
  o.saisie = () => p.evaluate(() => { const e = document.querySelector('.edition'); return e ? e.innerText.replace(/\n$/, '') : null; });
  return o;
}
