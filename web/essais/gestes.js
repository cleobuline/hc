// LES GESTES DE TOUS LES JOURS : taper dans un champ, remplir au seau,
// sélectionner, copier, coller, aplatir les couleurs. Chacun a été cassé un
// jour ; la date et le récit sont à côté.
const { lance } = require('./banc');

lance('gestes', [
  // Du 17 au 22 décembre, un clic ouvrait la zone de saisie et le redessin lui
  // reprenait le clavier : les lettres partaient à la carte. Personne ne
  // l'avait vu, aucun essai ne tapait dans un champ.
  ['taper dans un champ', async (o, dit) => {
    await o.champ('');
    await o.p.keyboard.type('bonjour', { delay: 40 });
    dit('les lettres y sont', await o.saisie() === 'bonjour', await o.saisie());
    dit('le noyau les reçoit', await o.fais('put last card field') === 'bonjour');
  }],
  ['taper pendant qu’un idle redessine', async (o, dit) => {
    await o.fais('set the script of this card to "on idle" & return & "put the ticks into card field 1" & return & "end idle"');
    await o.champ('');
    await o.p.keyboard.type('sans perdre une lettre', { delay: 60 });
    dit('tout y est', await o.saisie() === 'sans perdre une lettre', await o.saisie());
  }],
  // La couleur dans la fenêtre Text Style (Style ▸ Other…), voulue par
  // l'utilisatrice le 23 décembre, et là sur son idée.
  ['la couleur du texte d’un champ', async (o, dit) => {
    await o.champ('un deux trois');
    await o.p.keyboard.press('Home');
    for (let i = 0; i < 3; i++) await o.p.keyboard.press('ArrowRight');
    for (let i = 0; i < 4; i++) await o.p.keyboard.press('Shift+ArrowRight');
    const pose = async nom => { await o.menu('Style', 'Other'); await o.p.click(`#st-couleurs button[title="${nom}"]`); await o.p.click('#st-ok'); await o.dors(90); };
    const teintes = () => o.p.evaluate(() => [...document.querySelectorAll('.edition [data-run]')].filter(e => e.style.color).map(e => e.textContent + ' ' + e.style.color).join(' | '));
    await pose('Red'); dit('« deux » est rouge', await teintes() === 'deux rgb(221, 9, 7)', await teintes());
    await o.touche('Control+z'); dit('⌘Z l’ôte', await teintes() === '', await teintes());
    await o.touche('Control+z'); dit('⌘Z le remet', await teintes() === 'deux rgb(221, 9, 7)', await teintes());
    await pose('Blue'); dit('le choix tient encore', await teintes() === 'deux rgb(0, 0, 211)', await teintes());
    // Sans texte choisi : ce qu'on va taper.
    await o.p.keyboard.press('End'); await pose('Green');
    await o.p.keyboard.type(' quatre', { delay: 40 });
    dit('la frappe est verte', (await teintes()).endsWith(' quatre rgb(31, 183, 20)'), await teintes());
    dit('le texte est entier', await o.saisie() === 'un deux trois quatre', await o.saisie());
    dit('le noyau garde le bleu', await o.fais('put the textColor of char 4 to 7 of last card field') === '0,0,211');
    dit('et le vert', await o.fais('put the textColor of char 16 of last card field') === '31,183,20');
    await o.fais('choose text tool'); await o.menu('Style', 'Other');
    dit('cachée pour le texte peint', await o.p.locator('#st-couleurs').isHidden());
  }],
  // Vu sur une capture de l'utilisatrice le 23 décembre : à Fixed Line
  // Height, les mots de tailles mélangées montaient en escalier.
  ['des tailles mélangées sur une même base', async (o, dit) => {
    await o.fais('doMenu "New Field"'); await o.fais('set the rect of last card field to 20,20,480,320');
    await o.fais('put "ceci est un texte" & return & "et une petite ligne" into last card field');
    await o.fais('set the textSize of char 1 to 4 of last card field to 48'); await o.fais('set the textSize of char 6 to 8 of last card field to 24');
    // La base d'un mot : le pied d'un repère vide posé juste devant lui.
    const bases = () => o.p.evaluate(() => {
      const l = [...document.querySelectorAll('#carte .champ')], f = document.querySelector('.edition') || l[l.length - 1], res = {};
      for (const sp of [...f.querySelectorAll('span')].filter(s => s.textContent.trim())) {
        const q = document.createElement('i'); q.style.cssText = 'display:inline-block;width:0;height:0'; sp.prepend(q);
        res[sp.textContent.trim().split(/\s/)[0]] = Math.round(q.getBoundingClientRect().bottom); q.remove();
      }
      return res; });
    for (const lignes of ['false', 'true']) {
      await o.fais(`set the showLines of last card field to ${lignes}`); await o.fais('set the fixedLineHeight of last card field to true'); await o.dors(150);
      const b = await bases(), v = ['ceci', 'est', 'un'].map(m => b[m]);
      dit(`showLines ${lignes}`, v.every(x => x !== undefined) && Math.max(...v) - Math.min(...v) <= 1, JSON.stringify(b));
    }
    dit('le texte n’a pas changé', (await o.fais('put line 1 of last card field')) === 'ceci est un texte');
    // Ouvert en saisie, une ligne trop longue : le curseur et le texte tiennent.
    await o.fais('choose browse tool'); await o.p.mouse.click(...await o.p.evaluate(() => { const l = [...document.querySelectorAll('#carte .champ')], q = l[l.length - 1].getBoundingClientRect(); return [q.x + 400, q.y + 200]; })); await o.dors(250);
    await o.p.keyboard.type(' et la suite', { delay: 40 });
    dit('on tape toujours au bon endroit', (await o.saisie()).endsWith('ligne et la suite'), await o.saisie());
    const b = await bases(), v = ['ceci', 'est', 'un'].map(m => b[m]); dit('en saisie aussi', Math.max(...v) - Math.min(...v) <= 1, JSON.stringify(b));
  }],
  // Rapporté par l'utilisatrice le 23 décembre, sur « HyperTalk Reference »
  // d'Apple : son titre, en contour sur une bande noire, sortait noir sur noir.
  ['le contour est blanc dedans', async (o, dit) => {
    await o.fais('set the pattern to 2'); await o.fais('set the filled to true'); await o.fais('choose rectangle tool'); await o.fais('drag from 20,20 to 400,80');
    await o.fais('doMenu "New Field"'); await o.fais('set the style of last card field to transparent'); await o.fais('set the rect of last card field to 30,30,390,70');
    await o.fais('set the textSize of last card field to 24'); await o.fais('put "TITRE" into last card field'); await o.fais('choose browse tool');
    const compte = o.ecran;
    dit('sans contour, noir sur noir', (await compte(30, 30, 200, 40))[0] === 0, await compte(30, 30, 200, 40));
    await o.fais('set the textStyle of last card field to outline'); await o.dors(150);
    dit('en contour, blanc sur noir', (await compte(30, 30, 200, 40))[0] > 100, await compte(30, 30, 200, 40));
    await o.fais('set the loc of last card field to 210,200'); await o.dors(150);
    dit('sur du blanc, le liseré se voit', (await compte(30, 180, 200, 40))[1] > 100, await compte(30, 180, 200, 40));
  }],
  // Rapporté par l'utilisatrice le 23 décembre : la flèche de « HyperTalk
  // Reference », un bouton transparent allumé dont l'icône manquait, était une
  // barre noire. L'appli inverse l'icône, ou la zone s'il n'y en a pas.
  ['un bouton transparent allumé', async (o, dit) => {
    await o.fais('doMenu "New Button"'); await o.fais('set the style of last card button to transparent');
    await o.fais('set the rect of last card button to 100,100,200,140'); await o.fais('set the showName of last card button to false');
    await o.fais('choose browse tool'); await o.fais('set the hilite of last card button to true'); await o.dors(150);
    const noirs = async () => (await o.ecran(100, 100, 100, 40))[1];
    dit('sans icône, la zone s’inverse', await noirs() > 3900, await noirs());
    await o.fais('set the icon of last card button to 31234'); await o.dors(150);
    dit('icône introuvable : rien', await noirs() === 0, await noirs());
    await o.fais('set the icon of last card button to 1000'); await o.dors(150);
    dit('avec une icône, pas de cadre noir', await noirs() < 1100, await noirs());
  }],
  // Le 22 décembre : le bord net d'un pixel avait des trous, et les parts des
  // camemberts de Graph Maker coloriaient toute la carte.
  ['le seau reste dans la forme', async (o, dit) => {
    await o.fais('choose pencil tool'); await o.fais('drag from 1,1 to 2,1');
    for (const e of [1, 2]) for (const outil of ['oval', 'round rect', 'regular polygon'])
      for (const [w, h] of [[31, 57], [104, 90], [77, 23], [138, 121], [60, 60]]) {
        await o.fais('doMenu "Clear Picture"'); await o.fais(`set the lineSize to ${e}`); await o.fais(`choose ${outil} tool`);
        await o.fais(`drag from ${200 - w},${170 - h} to ${201 + w},${170 + h}`);
        await o.fais('choose bucket tool');
        const c = outil === 'regular polygon' ? [200 - w, 170 - h] : [200, 170];     // il se tire depuis son centre
        if (c[0] < 4 || c[1] < 4) continue;
        await o.fais(`click at ${c}`);
        dit(`${outil} ${w} × ${h}, trait de ${e}`, await o.point(505, 335) === 0);
      }
  }],
  ['un camembert', async (o, dit) => {
    await o.fais('set the lineSize to 1'); await o.fais('choose oval tool'); await o.fais('drag from 100,40 to 360,300');
    await o.fais('choose line tool');
    for (let i = 0; i < 7; i++) { const a = i * 2 * Math.PI / 7; await o.fais(`drag from 230,170 to ${230 + Math.round(130 * Math.sin(a))},${170 - Math.round(130 * Math.cos(a))}`); }
    await o.fais('choose bucket tool');
    for (let i = 0; i < 7; i++) { const a = (i + .5) * 2 * Math.PI / 7; await o.fais(`click at ${230 + Math.round(127 * Math.sin(a))},${170 - Math.round(127 * Math.cos(a))}`); }
    dit('la carte reste blanche autour', await o.point(20, 20) === 0 && await o.point(500, 330) === 0);
    dit('les parts sont remplies', await o.points() > 40000, await o.points());
  }],
  ['the antialiasing', async (o, dit) => {
    await o.fais('set the lineSize to 1'); await o.fais('choose oval tool');
    dit('faux au départ', await o.fais('put the antialiasing') === 'false');
    await o.fais('drag from 20,20 to 120,90'); dit('la peinture est nette', await o.demiTeintes() === 0);
    await o.fais('set the antialiasing to true'); dit('posé', await o.fais('put the antialiasing') === 'true');
    await o.fais('drag from 140,20 to 240,90'); dit('la peinture est lissée', await o.demiTeintes() > 0);
    await o.menu('Options', 'Antialiasing'); dit('le menu bascule', await o.fais('put the antialiasing') === 'false');
  }],
  // Le 22 décembre : Select All laissait le pinceau en main, et Cut et Copy gris.
  ['Select All, puis Cut, Copy, Paste', async (o, dit) => {
    await o.fais('set the filled to true'); await o.fais('choose oval tool'); await o.fais('drag from 80,60 to 220,200');
    await o.fais('choose brush tool');
    const n = await o.points();
    await o.menu('Paint', 'Select All');
    dit('l’outil Select vient avec', await o.outil() === 'select', await o.outil());
    for (const a of ['Cut', 'Copy', 'Clear']) dit(a + ' n’est pas gris', !await o.gris('Edit', a));
    await o.lache(); await o.touche('Control+x'); dit('coupé', await o.points() === 0, await o.points());
    await o.touche('Control+v'); await o.dors(200); dit('collé, il flotte', await o.flotte() > 0);
    await o.fais('choose pencil tool'); dit('posé', await o.points() === n, await o.points());
  }],
  // Voulu par l'utilisatrice : à la main, 1, 2, 3… ; par script, un pixel, comme HyperCard.
  ['le crayon suit la taille de trait', async (o, dit) => {
    await o.fais('choose pencil tool');
    for (const n of [1, 2, 3, 4, 8]) {
      await o.fais('set the lineSize to ' + n);
      await o.tire([100, 100], [140, 100], [140, 130]);
      const lu = await o.points(), dû = 71 * n + n * (n - 1);   // l'équerre : 71 pas, un carré au départ
      dit('taille ' + n, lu === dû, lu + ' points, ' + dû + ' attendus');
      await o.fais('choose select tool'); await o.fais('drag from 60,60 to 200,200'); await o.fais('doMenu "Clear Picture"'); await o.fais('choose pencil tool');
      dit('effacé', await o.points() === 0, await o.points());
    }
    await o.fais('drag from 100,100 to 140,100'); dit('par script, un pixel', await o.points() === 41, await o.points());
  }],
  ['le crayon efface ce qu’il a dessiné', async (o, dit) => {
    const noirs = async () => (await o.ecran(90, 90, 80, 60))[1];
    for (const transp of ['false', 'true']) {
      await o.fais('choose pencil tool'); await o.fais('set the lineSize to 1'); await o.fais('set the transparent to ' + transp);
      await o.clique(100, 100); dit('un clic pose un point', await noirs() === 1, await noirs());
      await o.clique(100, 100); dit('un second l’efface', await noirs() === 0, await noirs());
      await o.clique(100, 100); dit('un troisième le repose', await noirs() === 1, await noirs());
      await o.clique(100, 100);
      await o.fais('set the lineSize to 3');
      await o.tire([100, 100], [150, 100], [150, 130]); const n = await noirs(); dit('un trait', n === 249, n);
      await o.tire([100, 100], [150, 100]); dit('repasser efface, à la même largeur', await noirs() === 249 - 159, await noirs());
      await o.lache(); await o.touche('Control+z'); dit('⌘Z le rend', await noirs() === 249, await noirs());
      await o.fais('choose select tool'); await o.fais('drag from 60,60 to 200,200'); await o.fais('doMenu "Clear Picture"');
    }
    await o.fais('choose pencil tool'); await o.fais('click at 100,100'); await o.fais('click at 100,100');
    dit('par script aussi', await noirs() === 0, await noirs());
  }],
  ['le double-clic change une teinte d’icône', async (o, dit) => {
    const p = o.p;
    await o.fais('doMenu "New Button"'); await o.fais('choose button tool');
    await p.locator('#carte .bouton').last().dblclick(); await o.dors(200);
    await p.click('#fiche-corps button:has-text("Icon")'); await o.dors(200);
    await p.locator('#ic-grille img').nth(3).click(); await p.check('#ic-couleur');
    await p.evaluate(() => { window.demandes = 0; window.gardee = document.querySelectorAll('#ic-pal div')[1];
      document.getElementById('ic-teinte').addEventListener('click', ev => { window.demandes++; ev.preventDefault(); }); });
    const c = p.locator('#ic-pal div').nth(1);
    // Firefox perd le double-clic si la case est refaite entre les deux clics.
    await c.click(); dit('la case reste la même', await p.evaluate(() => window.gardee.isConnected && window.gardee.classList.contains('choisie')));
    await o.dors(600); await c.dblclick(); dit('le sélecteur est demandé', await p.evaluate(() => window.demandes) === 1);
    const a = await c.boundingBox(), b = await p.locator('#ic-teinte').boundingBox();
    dit('il s’ouvre près de la case', Math.abs(a.x - b.x) < 3 && Math.abs(a.y - b.y) < 3, JSON.stringify([a, b]));
    await p.evaluate(() => { const e = document.getElementById('ic-teinte'); e.value = '#ff0000'; e.dispatchEvent(new Event('input')); e.dispatchEvent(new Event('change')); });
    dit('la teinte change', await c.evaluate(e => getComputedStyle(e).backgroundColor) === 'rgb(255, 0, 0)');
  }],
  // Brave brouille chaque relecture du canevas : le tore y prenait deux minutes.
  ['une forme droite se remplit sans relire le canevas', async (o, dit) => {
    await o.fais('set the filled to true'); await o.fais('set the pattern to 2'); await o.fais('choose polygon tool');
    await o.p.evaluate(() => { window.lues = 0; const f = CanvasRenderingContext2D.prototype.getImageData; CanvasRenderingContext2D.prototype.getImageData = function (...a) { window.lues++; return f.apply(this, a); }; });
    // Deux triangles qui partagent leur grand côté : un rectangle, sans trou.
    for (const l of ['click at 50,50', 'click at 150,50', 'click twice at 150,110', 'click at 50,50', 'click at 150,110', 'click twice at 50,110']) await o.fais(l);
    dit('aucune relecture', await o.p.evaluate(() => window.lues) === 0, await o.p.evaluate(() => window.lues));
    dit('le rectangle est plein', await o.points() === 101 * 61, await o.points());
    dit('sans demi-teinte', await o.demiTeintes() === 0);
  }],
  // L'essai des courbes souples (le chameau de l'utilisatrice, 24 décembre).
  ['Smooth Polygon passe par les points cliqués', async (o, dit) => {
    const P = [[60, 150], [120, 60], [180, 150], [240, 60], [300, 150]];
    const trace = async () => { for (const q of P) { await o.clique(...q); await o.dors(450); } const r = await o.p.locator('#carte').boundingBox(); await o.p.mouse.dblclick(r.x + 360, r.y + 60); await o.dors(150); };
    const pres = async (x, y) => (await Promise.all([[0, 0], [-1, 0], [1, 0], [0, -1], [0, 1]].map(d => o.point(x + d[0], y + d[1])))).some(Boolean);
    await o.fais('choose polygon tool'); await o.fais('set the lineSize to 1');
    await trace(); dit('sans la coche, des lignes droites', await o.point(90, 105) === 255, await o.point(90, 105));
    await o.lache(); await o.touche('Control+z'); dit('⌘Z l’enlève', await o.points() === 0, await o.points());
    dit('décochée au départ', await o.fais('put the polySmooth') === 'false');
    await o.fais('set the polySmooth to true'); dit('un script la pose', await o.fais('put the polySmooth') === 'true'); await trace();
    for (const q of [...P.slice(1), [360, 60]]) dit('passe par ' + q, await pres(...q));
    // Entre deux points, la courbe s'écarte de la corde : elle est souple.
    dit('quitte la corde', !await pres(210, 105) || !await pres(135, 82), '');
    dit('s’arrondit en haut', await o.point(115, 67) === 0 || await o.point(125, 67) === 0);
    await o.lache(); await o.touche('Control+z'); dit('⌘Z aussi', await o.points() === 0, await o.points());
    // Majuscule : un coin. Tous les points en coins, ce sont les lignes droites.
    await o.p.keyboard.down('Shift'); await trace(); await o.p.keyboard.up('Shift');
    dit('Majuscule fait des coins', await pres(135, 82) && await pres(90, 105) && await pres(150, 105) && await pres(210, 105));
    await o.lache(); await o.touche('Control+z');
    await o.fais('click at 60,150'); await o.fais('click at 120,60 with shiftKey'); await o.fais('click twice at 180,150');
    dit('par script, with shiftKey', await pres(90, 105) && await pres(150, 105));
    await o.menu('Options', 'Smooth Polygon'); dit('le menu la bascule', await o.fais('put the polySmooth') === 'false');
  }],
  // Sans voix demandée, Firefox prenait Zarvox, la page étant en anglais.
  ['speak prend la voix du système', async (o, dit) => {
    await o.p.evaluate(() => {
      const V = (name, lang, d) => ({ name, lang, default: !!d });
      window.voix = [V('Albert', 'en-US'), V('Alex', 'en-US'), V('Amélie', 'fr-CA'), V('Aurélie', 'fr-FR'), V('Thomas', 'fr-FR', true), V('Zarvox', 'en-US')];
      window.dits = [];
      window.SpeechSynthesisUtterance = function (t) { this.text = t; };
      speechSynthesis.getVoices = () => window.voix; speechSynthesis.speak = u => window.dits.push(u.voice ? u.voice.name + '/' + u.lang : 'aucune/' + u.lang);
    });
    const dite = async l => { await o.fais(l); return o.p.evaluate(() => window.dits.pop()); };
    for (const [l, v] of [['speak "a"', 'Thomas/fr-FR'], ['speak "a" with voice "Zarvox"', 'Zarvox/en-US'], ['speak "a"', 'Thomas/fr-FR'],
                          ['speak "a" with voice "aurelie"', 'Aurélie/fr-FR'], ['speak "a" with voice "personne"', 'Thomas/fr-FR']]) {
      const d = await dite(l); dit(l, d === v, d);
    }
    await o.p.evaluate(() => window.voix.forEach(v => { v.default = false; }));
    const d = await dite('speak "a"'); dit('sans voix du système, la langue du visiteur', d === 'Alex/en-US', d);
  }],
  ['la boîte de message répond deux fois la même chose', async (o, dit) => {
    for (const l of ['put 13', 'put 13', 'put 6+7']) { const v = await o.fais(l); dit(l, v === '13', v); }
    await o.fais('go next card'); const v = await o.fais('beep 0'); dit('sans réponse, la ligne reste', v === 'beep 0', v);
  }],
  // Dans l'appli Mac, l'ancienne sélection restait active après Copy, et le
  // clic sur le collage le posait (rapporté le 24 décembre).
  ['Copy, Paste, et le collage se prend à la souris', async (o, dit) => {
    await o.fais('set the filled to true'); await o.fais('choose rectangle tool'); await o.fais('drag from 40,40 to 80,80');
    await o.fais('choose select tool'); await o.tire([30, 30], [90, 90]);
    await o.touche('Control+c'); await o.touche('Control+v');
    dit('le collage flotte', await o.flotte() > 0);
    await o.tire([256, 171], [406, 271]); await o.fais('choose browse tool'); await o.dors(150);
    dit('le trait est à la nouvelle place', await o.point(386, 251) > 0 || await o.point(406, 271) > 0, await o.points());
    dit('et pas au milieu', await o.point(256, 171) === 0);
    dit('l’original est resté', await o.point(40, 60) > 0);
  }],
  // La treizième pièce, le 25 décembre : la forme décide du sens.
  ['Le slider se tire', async (o, dit) => {
    const val = () => o.fais('put the thumbPosition of card button "S"'), S = 'card button "S"';
    await o.fais('doMenu "New Button"'); await o.fais('set the name of last card button to "S"'); await o.fais(`set the style of ${S} to slider`);
    await o.fais('doMenu "New Field"'); await o.fais('set the name of last card field to "F"'); await o.fais('choose browse tool'); await o.fais('set the rect of card field "F" to 300,280,500,320');
    await o.fais(`set the script of ${S} to "on scrollbarDrag v" & return & "put v into last card field" & return & "end scrollbarDrag" & return & "on mouseUp" & return & "put space after last card field" & return & "end mouseUp"`);
    await o.fais(`set the rect of ${S} to 50,50,300,90`);
    await o.tire([175, 78], [400, 300]); await o.dors(150);
    dit('couché, au bout à droite, lâché dehors', +await val() === 100, await val());
    let f = await o.fais('put card field "F"'); dit('scrollbarDrag puis mouseUp', f === '100 ', f);
    await o.tire([285, 78], [55, 78]); await o.dors(150); dit('et à gauche', +await val() === 0, await val());
    await o.fais(`put "start 100" & return & "end 200" & return & "step 25" into ${S}`);
    await o.fais(`set the rect of ${S} to 50,50,90,300`);
    await o.tire([70, 170], [70, 52]); await o.dors(150); dit('debout, le haut est la fin', +await val() === 200, await val());
    await o.tire([70, 60], [70, 170]); await o.dors(150); dit('calé sur le pas', +await val() % 25 === 0 && +await val() > 100 && +await val() < 200, await val());
    await o.fais(`set the thumbPosition of ${S} to 100`); await o.fais(`set the enabled of ${S} to false`);
    await o.tire([70, 170], [70, 52]); await o.dors(150); dit('éteint, il ne bouge pas', +await val() === 100, await val());
  }],
  ['Le rotator se tire vers le haut', async (o, dit) => {
    const R = 'card button "R"', val = async () => +await o.fais(`put the thumbPosition of ${R}`);
    await o.fais('doMenu "New Button"'); await o.fais('set the name of last card button to "R"'); await o.fais('choose browse tool');
    await o.fais(`set the style of ${R} to rotator`); await o.fais(`set the rect of ${R} to 300,200,370,284`);
    let v; await o.tire([310, 210], [310, 135]); await o.dors(150); v = await val(); dit('75 points, la moitié', v === 50, v);
    await o.tire([310, 210], [310, 210]); v = await val(); dit('un clic ne change rien', v === 50, v);
    await o.p.keyboard.down('Shift'); await o.tire([310, 210], [310, 285]); await o.p.keyboard.up('Shift'); await o.dors(150);
    v = await val(); dit('Majuscule : cinq fois plus fin', v === 40, v);
    await o.tire([310, 210], [500, 210]); await o.dors(150); v = await val(); dit('vers la droite, au bout', v === 100, v);
  }],
  // Le 26 décembre : la phrase à donner aux gens (« edit script of this
  // card ») répondait qu'il n'y avait pas d'éditeur.
  ['edit script of ouvre l’éditeur', async (o, dit) => {
    const texte = () => o.p.inputValue('#editeur-texte'), titre = () => o.p.textContent('#editeur-titre');
    await o.fais('doMenu "New Button"'); await o.fais('set the name of last card button to "E"'); await o.fais('choose browse tool');
    await o.fais('set the script of card button "E" to "on mouseUp" & return & "  put 1 into x" & return & "  edit script of this card" & return & "end mouseUp"');
    await o.fais('edit script of card button "E"'); await o.dors(150);
    dit('par la boîte', await o.p.locator('#editeur').isVisible() && (await texte()).startsWith('on mouseUp') && (await titre()).includes('"E"'), await titre());
    await o.p.click('#editeur-annule');
    await o.fais('set the script of this card to "-- la carte"');
    await o.fais('send mouseUp to card button "E"'); await o.dors(200);
    dit('par un script', await o.p.locator('#editeur').isVisible() && await texte() === '-- la carte', await texte());
    await o.p.fill('#editeur-texte', '-- changé'); await o.p.click('#editeur-ok');
    dit('OK le pose', await o.fais('put the script of this card') === '-- changé');
    await o.fais('edit script of card button "Absent"'); await o.dors(150);
    dit('un absent n’ouvre rien', await o.p.locator('#editeur').isHidden());
  }],
  // La table d'onde, essayée le 25 décembre : on écoute, au bout de la chaîne.
  ['play wave sonne juste, et se tait', async (o, dit) => {
    await o.p.evaluate(() => { const c = AudioNode.prototype.connect;
      AudioNode.prototype.connect = function (d, ...r) { if (d instanceof AudioDestinationNode && this !== window.an) { if (!window.an) { window.an = this.context.createAnalyser(); an.fftSize = 16384; an.smoothingTimeConstant = 0; c.call(an, d); } return c.call(this, an); } return c.call(this, d, ...r); };
      window.pic = () => { const f = new Float32Array(an.frequencyBinCount); an.getFloatFrequencyData(f); let m = 2; for (let i = 3; i < f.length; i++) if (f[i] > f[m]) m = i; return f[m] < -90 ? 0 : m * an.context.sampleRate / an.fftSize; }; });
    const pic = async () => { await o.dors(600); return o.p.evaluate(() => pic()); }, pres = (a, b) => Math.abs(a - b) < 4;
    await o.fais('play wave "0,50,0,-50" at 440'); let v = await pic(); dit('un la', pres(v, 440), v);
    await o.fais('play wave "0,50,0,-50,0,50,0,-50" at 330'); v = await pic(); dit('la table change', pres(v, 660), v);
    await o.fais('play stop'); v = await pic(); dit('play stop', v === 0, v);
    await o.fais('play wave "0,50,0,-50" at 440 attack 20 decay 9000'); await o.fais('play stop'); v = await pic(); dit('elle résonne après play stop', pres(v, 440), v);
    await o.fais('play wave "0,50,0,-50" at 440'); await o.lache(); await o.touche('Control+.'); v = await pic(); dit('⌘-.', v === 0, v);
    await o.fais('play wave "0,50,0,-50" at 440'); await o.fais('go home'); v = await pic(); dit('la pile quittée', v === 0, v);
  }],
  // « Dadoom et pas doom », le 31 décembre : un dessin se glissait entre deux
  // ondes d'un même tambour. L'image doit pourtant passer si l'on joue sans fin.
  ['les ondes d’une frappe partent ensemble', async (o, dit) => {
    await o.p.evaluate(() => { window.L = []; const d = OscillatorNode.prototype.start; OscillatorNode.prototype.start = function (...a) { L.push(this.context.currentTime * 1000); return d.apply(this, a); }; });
    await o.fais('doMenu "New Button"');
    await o.fais('set the script of last card button to "on mouseUp" & return & "repeat with k = 1 to 6" & return & "wait 6 ticks" & return & "repeat 4" & return & "set the hilite of me to not the hilite of me" & return & "play wave " & quote & "0,50,0,-50" & quote & " at 100 attack 2 decay 30" & return & "play stop" & return & "end repeat" & return & "end repeat" & return & "end mouseUp"');
    await o.fais('send mouseUp to last card button'); for (let i = 0; i < 40 && await o.p.evaluate(() => L.length) < 24; i++) await o.dors(50);
    const l = await o.p.evaluate(() => L), e = []; for (let i = 0; i + 3 < l.length; i += 4) e.push(l[i + 3] - l[i]);
    dit('vingt-quatre ondes', l.length === 24, l.length); dit('six frappes nettes', Math.max(...e) < 1, e.map(x => x.toFixed(1)).join(' '));
  }],
  // Reproché à HC le 31 décembre : « beep » était compris, et muet. On écoute
  // au bout de la chaîne : le plus fort de ce qui passe, tous les 10 ms.
  ['beep sonne, et compte', async (o, dit) => {
    await o.p.evaluate(() => { const c = AudioNode.prototype.connect;
      AudioNode.prototype.connect = function (d, ...r) { if (d instanceof AudioDestinationNode && this !== window.ab) { if (!window.ab) { window.ab = this.context.createAnalyser(); ab.fftSize = 1024; c.call(ab, d); } return c.call(this, ab); } return c.call(this, d, ...r); };
      window.coups = 0; let haut = false;
      setInterval(() => { if (!window.ab) return; const f = new Float32Array(1024); ab.getFloatTimeDomainData(f); const h = f.some(x => Math.abs(x) > .05); if (h && !haut) coups++; haut = h; }, 10); });
    const joue = async s => { await o.p.evaluate(() => { coups = 0; }); await o.fais(s); await o.dors(1100); return o.p.evaluate(() => coups); };
    let v = await joue('beep'); dit('un coup', v === 1, v);
    v = await joue('beep 3'); dit('beep 3 : trois coups', v === 3, v);
    // Mesuré dans HyperCard par l'utilisatrice : « beep 3 » prend 0 tick.
    await o.fais('put the ticks into t'); await o.fais('beep 20'); v = +await o.fais('put the ticks - t'); dit('le script n’attend pas', v < 30, v);
    await o.p.evaluate(() => { coups = 0; }); await o.lache(); await o.touche('Control+.'); await o.dors(700); v = await o.p.evaluate(() => coups); dit('⌘-. le fait taire', v <= 1, v);
  }],
  // Rapporté par l'utilisatrice le 25 décembre, sur son Galaxy : les touches
  // de MinSynth restaient muettes tant qu'on les tenait.
  ['Au doigt, mouseDown part dès le toucher', async (o, dit) => {
    const F = 'card field "F"', lu = () => o.fais(`put ${F}`);
    await o.fais('doMenu "New Field"'); await o.fais('set the name of last card field to "F"'); await o.fais('set the rect of card field "F" to 300,280,500,320');
    for (const [n, x] of [['A', 40], ['B', 140]]) {
      await o.fais('doMenu "New Button"'); await o.fais(`set the name of last card button to "${n}"`); await o.fais(`set the rect of card button "${n}" to ${x},50,${x + 80},90`);
      await o.fais(`set the script of card button "${n}" to "on mouseDown" & return & "put ${n.toLowerCase()} after last card field" & return & "end mouseDown" & return & "on mouseUp" & return & "put ${n === 'A' ? 1 : 2} after last card field" & return & "end mouseUp"`);
    }
    await o.fais('choose browse tool');
    const doigt = (type, id, x) => o.p.evaluate(([type, id, x]) => { const c = document.getElementById('carte'), r = c.getBoundingClientRect(), X = r.left + x, Y = r.top + 70;
      const e = new PointerEvent(type, { pointerId: id, pointerType: 'touch', clientX: X, clientY: Y, bubbles: true, cancelable: true }); document.elementFromPoint(X, Y).dispatchEvent(e); return e.defaultPrevented; }, [type, id, x]).then(async v => { await o.dors(120); return v; });
    dit('pas de clic de rattrapage', await doigt('pointerdown', 5, 80)); let v = await lu(); dit('tenu : mouseDown seul', v === 'a', v);
    await doigt('pointerup', 5, 80); v = await lu(); dit('levé : mouseUp', v === 'a1', v);
    await doigt('pointerdown', 6, 80); await doigt('pointerdown', 7, 180); await doigt('pointerup', 6, 80); v = await lu(); dit('deux doigts : l’un lâche, l’autre prend', v === 'a1a1b', v);
    dit('the mouse reste down', await o.fais('put the mouse') === 'down'); await doigt('pointerup', 7, 180); v = await lu(); dit('puis le second', v === 'a1a1b2', v);
  }],
  // La liste des formats, idée de l'utilisatrice, le 24 décembre.
  ['New Stack à la taille voulue', async (o, dit) => {
    const q = async (nom, geste) => {
      await o.fais('doMenu "New Stack…"'); await o.dors(80); await o.p.fill('#nouvelle-nom', nom);
      if (geste) await geste();
      await o.p.click('#nouvelle-ok'); await o.dors(300);
      return await o.fais('put the width of this card & "," & the height of this card');
    };
    let v = await q('Un'); dit('classique d’office', v === '512,342', v);
    v = await q('Deux', () => o.p.selectOption('#nouvelle-format', { label: 'Flyer A5' })); dit('Flyer A5', v === '420,595', v);
    await o.fais('choose line tool'); await o.fais('set the lineSize to 4');
    const a = await o.empreinte(); await o.fais('drag from 300,560 to 400,580'); dit('on peint jusqu’en bas', await o.empreinte() !== a);
    v = await q('Trois', async () => { await o.p.selectOption('#nouvelle-format', { label: 'Flyer A5' }); await o.p.click('#nouvelle-paysage'); });
    dit('couché', v === '595,420', v);
    v = await q('Quatre', async () => { await o.p.fill('#nouvelle-l', '300'); await o.p.fill('#nouvelle-h', '200'); dit('la liste dit Custom', await o.p.inputValue('#nouvelle-format') === ''); });
    dit('sur mesure', v === '300,200', v);
    v = await q('Cinq', () => o.p.fill('#nouvelle-l', '')); dit('un nombre vide reste raisonnable', v === '64,342', v);
  }],
  // Voulu ainsi par l'utilisatrice : la tirette glisse, l'image attend le lâcher.
  ['Flatten Colors dessine au relâchement', async (o, dit) => {
    await o.fais('choose line tool'); await o.fais('set the lineSize to 8');
    for (let i = 0; i < 24; i++) { await o.fais(`set the foreColor to "${i * 10},${255 - i * 10},${(i * 53) % 256}"`); await o.fais(`drag from ${20 + i * 18},20 to ${20 + i * 18},300`); }
    const avant = await o.couleurs(), a = await o.empreinte();
    await o.fais('doMenu "Flatten Colors…"'); await o.dors(150);
    dit('huit couleurs à l’ouverture', await o.couleurs() <= 8, await o.couleurs());
    const r = await o.p.locator('#ap-nombre').boundingBox(), y = r.y + r.height / 2, x = r.x + 8 + (r.width - 16) * 6 / 30, vu = () => o.p.textContent('#ap-vu');
    const huit = await o.empreinte();
    await o.p.mouse.move(x, y); await o.p.mouse.down(); await o.p.mouse.move(x + 60, y, { steps: 6 }); await o.dors(250);
    dit('le nombre suit', +await vu() > 12, await vu()); dit('l’image attend', await o.empreinte() === huit);
    await o.p.mouse.up(); await o.dors(200); dit('elle se dessine au lâcher', await o.empreinte() !== huit);
    await o.p.click('#ap-ok'); await o.lache(); await o.touche('Control+z');
    dit('⌘Z rend l’image d’avant', await o.empreinte() === a && await o.couleurs() === avant);
  }],
  // Les palettes d'une pile d'Apple, demandées par l'utilisatrice pour « Qui
  // suis-je ? » (1993). Une PLTE à deux boutons et sa PICT, montées ici.
  ['Une palette s’ouvre, se presse, se déplace et se ferme', async (o, dit) => {
    const m16 = (...v) => v.flatMap(x => [x >> 8 & 255, x & 255]);
    const bouton = (g, s) => { const b = [...m16(0, g, 20, g + 30, 0), s.length, ...Buffer.from(s, 'latin1')]; return b.length & 1 ? [...b, 0] : b; };
    const plte = [...m16(0, 2052, 0, 0, 9, 0, 0, 0, 0, 0, 0, 2), ...bouton(0, 'put "un" into msg'), ...bouton(32, 'put the hilitedButton of window "Essai" into msg')];
    const pict = [...m16(0, 0, 0, 20, 62, 0x11, 0x2ff, 0xc00), ...Array(24).fill(0), ...m16(0x90, 8, 0, 0, 20, 62, 0, 0, 20, 62, 0, 0, 20, 62, 0),
      ...Array(20).fill([255, 255, 255, 252, 63, 255, 255, 252]).flat(), ...m16(0xff)];
    const hexa = a => '| ' + Buffer.from(a).toString('hex').toUpperCase();
    const pile = `format 2\n\nstack "Avec"\nsize 400,300\nplteres 9 "Essai"\n${hexa(plte)}\nend plteres\nplteimage\n${hexa(pict)}\nend plteimage\nend stack\n\n` +
      'background "f"\nid 1\nend background\n\ncard "c" background "f" backgroundid 1\nid 2\nscript\n| on closePalette n\n|   put "fermée" && n into msg\n| end closePalette\nend script\nend card\n\nend hc-file\n';
    await o.p.setInputFiles('#fichier', { name: 'Avec.stack', mimeType: 'text/plain', buffer: Buffer.from(pile) }); await o.dors(500);
    await o.fais('palette "Essai", "50,60"');
    const w = o.p.locator('.pal'), cv = o.p.locator('.pal canvas');
    dit('elle est là', await w.count() === 1); if (!await w.count()) return;
    const point = () => cv.evaluate(c => [...c.getContext('2d').getImageData(5, 5, 1, 1).data].join());
    const r = await cv.boundingBox(), c = (await o.fais('put the topLeft of card window')).split(',').map(Number);
    dit('à sa place', Math.abs(r.x - c[0] - 50) <= 1 && Math.abs(r.y - c[1] - 60) <= 1, `${r.x},${r.y} pour ${c}`);
    dit('l’image', await point() === '0,0,0,255', await point());
    await o.p.mouse.move(r.x + 5, r.y + 5); await o.p.mouse.down(); await o.dors(60); dit('enfoncé, il s’inverse', await point() === '255,255,255,255');
    await o.p.mouse.move(r.x + 5, r.y + 90); await o.dors(60); dit('dehors, il se relève', await point() === '0,0,0,255');
    await o.p.fill('#boite', ''); await o.p.mouse.up(); await o.dors(120); dit('lâché dehors, rien', await o.p.inputValue('#boite') === '');
    await o.p.mouse.click(r.x + 5, r.y + 5); await o.dors(150); dit('le clic joue', await o.p.inputValue('#boite') === 'un', await o.p.inputValue('#boite'));
    await o.p.mouse.click(r.x + 40, r.y + 5); await o.dors(150); dit('le second reste allumé', await o.p.inputValue('#boite') === '2', await o.p.inputValue('#boite'));
    const b = await o.p.locator('.pal .titre').boundingBox();
    await o.p.mouse.move(b.x + 30, b.y + 4); await o.p.mouse.down(); await o.p.mouse.move(b.x + 70, b.y + 54, { steps: 4 }); await o.p.mouse.up(); await o.dors(60);
    const l = await o.fais('put the loc of window "Essai"'); dit('la barre la déplace', l === `${Math.round(r.x) + 40},${Math.round(r.y) + 50}`, l);
    await o.p.click('.pal .ferme'); await o.dors(200); dit('sa case la ferme', await w.count() === 0 && await o.p.inputValue('#boite') === 'fermée Essai', await o.p.inputValue('#boite'));
  }],
  // Les curseurs du Mac classique, demandés par pof le 30 décembre. L'image ne se
  // voit pas ici : on lit celle que la page demande, et son point chaud.
  ['Les curseurs sont ceux du Mac classique', async (o, dit) => {
    const lit = () => o.p.evaluate(() => { const c = getComputedStyle(document.getElementById('carte')).cursor; return [(c.match(/data:image\/png/g) || []).length, c.replace(/^.*\) /, '')].join(' '); });
    dit('la main de Browse', await lit() === '2 7 1, pointer', await lit());
    await o.fais('set the cursor to watch'); dit('la montre', await lit() === '2 8 9, wait', await lit());
    await o.fais('choose pencil tool'); dit('le crayon', await lit() === '2 1 16, crosshair', await lit());
    const b = await o.p.locator('#carte').boundingBox(); await o.p.mouse.move(b.x + 40, b.y + 40); await o.p.mouse.move(b.x + 60, b.y + 60); await o.dors(60);
    dit('il reste après un mouvement', await lit() === '2 1 16, crosshair', await lit());
    await o.fais('choose button tool'); dit('la flèche', await lit() === '2 2 2, default', await lit());
    await o.fais('choose browse tool');
  }],
]);
