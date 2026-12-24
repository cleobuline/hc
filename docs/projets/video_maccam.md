# MAC•CAM et la vidéo : filmer la fenêtre CAM

Une idée de l'utilisatrice, notée à sa demande le 24 décembre 2026 : « on
pourra intégrer la génération vidéo dans mac•cam ». Rien n'est commencé, et
rien n'est décidé d'autre que d'y penser.

## D'où ça vient

En 1990, elle avait fait un film QuickTime de Brian's Brain sur
*Synchronicity I* de Police, avec des centaines de copier-coller, un par pas.
Elle l'a refait en 2026 avec MacCam, son application de bureau, qui sait
produire la vidéo : « un vrai confort ». L'idée est d'avoir ce confort dans la
pile MAC•CAM, sous HC.

## Ce qu'on sait déjà

- Une image par **pas** de la machine, et non une capture de l'écran : aucune
  image ne se perd, quelle que soit la vitesse du Mac.
- Le module `maccam.wasm` est enfermé : il ne peut pas écrire de fichier. Ce
  serait à HC de recueillir les images de la fenêtre CAM et de faire le film.
- `send toscrap to window "CAM"` copie déjà la fenêtre au presse-papiers.
- Depuis le 20 novembre, « scale » garde la forme d'une fenêtre en hauteur :
  les films verticaux ont déjà leur fenêtre.

## À regarder le moment venu (rien n'est mesuré)

- Sur Mac : reprendre ce que fait MacCam de bureau (github.com/cleobuline/
  maccam-6).
- Dans HC-Web : les navigateurs enregistrent un canevas chacun à sa façon ; à
  essayer dans Firefox, Safari et Chrome.
- La musique : un fichier son posé sous les images.
- Les mots pour le dire en HyperTalk, à choisir avec elle.

## Quand

Après la 1.1.4 de janvier. Le projet SuperCollider (`supercollider.md`), prévu
pour la 1.1.5, irait bien avec : MAC•CAM ferait la musique et le film.
