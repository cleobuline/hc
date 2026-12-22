// UNDO, ⌘Z, dans la peinture et dans les champs (le 22 décembre).
//
// La règle : UN seul cran, comme HyperCard. ⌘Z défait, ⌘Z encore refait.
const { lance } = require('./banc');

// Faire un geste, défaire, refaire, défaire : l'image doit suivre.
const bascule = (avant, geste) => async (o, dit) => {
  await o.fais('choose pencil tool'); await o.fais('drag from 10,10 to 60,60');
  await avant(o);
  const a = await o.empreinte(); await geste(o); const b = await o.empreinte();
  await o.lache();
  await o.touche('Control+z'); dit('⌘Z défait', await o.empreinte() === a);
  await o.touche('Control+z'); dit('⌘Z refait', await o.empreinte() === b);
  await o.touche('Control+z'); dit('⌘Z défait encore', await o.empreinte() === a);
  dit('le geste a peint', a !== b);
};
const prend = outil => o => o.fais(`choose ${outil} tool`);
const rond = async o => { await o.fais('set the foreColor to "200,100,50"'); await o.fais('set the filled to true'); await o.fais('choose oval tool'); await o.fais('drag from 80,60 to 220,200'); };

lance('défaire', [
  ['crayon', bascule(prend('pencil'), o => o.tire([100, 100], [150, 120], [200, 180], [120, 200]))],
  ['pinceau', bascule(prend('brush'), o => o.tire([100, 150], [250, 160], [200, 250]))],
  ['aérographe', bascule(prend('spray'), o => o.tire([60, 150], [90, 160]))],
  ['ovale', bascule(prend('oval'), o => o.tire([200, 60], [300, 140]))],
  // Toute la traînée est UN geste.
  ['Draw Multiple', bascule(async o => { await o.fais('set the multiple to true'); await o.fais('set the multiSpace to 5'); await o.fais('choose oval tool'); }, o => o.tire([200, 60], [300, 140], [320, 60]))],
  ['seau', bascule(prend('bucket'), o => o.clique(250, 300))],
  ['texte peint, tout le mot d’un coup', bascule(prend('text'), async o => { await o.clique(40, 280); await o.p.keyboard.type('Bonjour', { delay: 120 }); })],
  ['Invert', bascule(async o => { await rond(o); await o.fais('choose select tool'); await o.fais('drag from 90,60 to 260,200'); }, o => o.fais('doMenu "Invert"'))],
  ['Dither Selection', bascule(rond, o => o.fais('doMenu "Dither Selection"'))],
  ['Clear Picture', bascule(rond, o => o.fais('doMenu "Clear Picture"'))],
  ['sélection déplacée puis posée', bascule(async o => { await rond(o); await o.fais('choose select tool'); await o.fais('drag from 90,60 to 260,200'); },
    async o => { await o.tire([150, 100], [250, 180]); await o.fais('choose select tool'); })],
  ['par le menu Edit, et par doMenu', async (o, dit) => {
    await o.fais('choose pencil tool'); await o.fais('drag from 5,5 to 90,90');
    const b = await o.empreinte();
    await o.menu('Edit', 'Undo'); dit('le menu défait', await o.empreinte() !== b);
    await o.fais('doMenu "Undo"'); dit('doMenu refait', await o.empreinte() === b);
  }],
  ['changer de carte l’oublie', async (o, dit) => {
    await o.fais('doMenu "New Card"'); await o.fais('choose pencil tool'); await o.fais('drag from 5,5 to 90,90');
    await o.fais('go prev'); await o.fais('go next');
    const a = await o.empreinte(); await o.lache(); await o.touche('Control+z');
    dit('rien ne bouge', await o.empreinte() === a);
  }],
  // LES CHAMPS. Rapporté par l'utilisatrice : « j'efface un, pomme Z le remet,
  // si je retape pomme Z ça efface tout ».
  ['champ : un mot effacé, remis, ré-effacé', async (o, dit) => {
    await o.champ('');
    await o.p.keyboard.type('ceci est un test');
    for (let i = 0; i < 5; i++) await o.p.keyboard.press('ArrowLeft');
    await o.touche('Backspace'); await o.touche('Backspace');
    dit('effacé', await o.saisie() === 'ceci est  test', await o.saisie());
    await o.touche('Control+z'); dit('remis', await o.saisie() === 'ceci est un test', await o.saisie());
    await o.touche('Control+z'); dit('ré-effacé, et rien d’autre', await o.saisie() === 'ceci est  test', await o.saisie());
  }],
  ['champ : Retour s’annule aussi', async (o, dit) => {
    await o.champ('ancien');
    await o.p.keyboard.press('End'); await o.p.keyboard.press('Enter'); await o.p.keyboard.type('b'); await o.dors(90);
    const b = await o.saisie();
    await o.touche('Control+z'); dit('défait', await o.saisie() === 'ancien', JSON.stringify(await o.saisie()));
    await o.touche('Control+z'); dit('refait', await o.saisie() === b, JSON.stringify(await o.saisie()));
  }],
]);
