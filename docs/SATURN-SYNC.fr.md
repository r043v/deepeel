# Synchronisation Saturn

## Clockwork Knight (USA, 3S), film 4236M

Le rejeu m0boy s'arrête juste après la scène de Betsy, au passage en
jeu. Le film ezgames69v3 est publié avec BizHawk 2.4.2 (50 667 trames,
fiche TASVideos).
Les essais antérieurs et leurs modes de démarrage sont décrits dans
[SATURN.fr.md](SATURN.fr.md#clockwork-knight).

Plan de travail : reproduire le symptôme en capture DSY3, distinguer un
arrêt de l’hôte d’un blocage du jeu, puis remonter au premier écart causal.
Vérifier ensuite le passage au niveau avec le même film et conserver les
repères de comparaison dans ce journal.

## État du diagnostic

- Le rejeu HLE saute 460 trames BIOS. Les captures locales sont dans
  `output/ck-sync/`. La référence de travail est
  `~/ck-align/saturnus-shift-4400.dsy` (Saturnus, masques décalés de
  240 trames). Les numéros de trame des deux captures ont des origines
  différentes.
- À vitesse CD normale, le rejeu headless s'arrête à la trame physique
  2770. À vitesse ×4, `terminal.dsy3` conserve l'état d'arrêt dans
  l'échantillon 1697. L'instruction `MOV.L @(4,R5),R6` à
  `$0600ECFA`, en slot de délai, lit l'adresse non alignée
  `$F9FB5853`. La pile d'exception contient `$0600ECF8` et le
  vecteur 9 mène au gestionnaire qui exécute `SLEEP` à `$060032EE`.
- À vitesse ×4, le domaine DSY3 `lram` (offset `$FA528`) passe de
  `$002F57E4` (échantillon 37) à `$F9FB584F` (321). La référence
  Saturnus initialise le même emplacement à `$002F57E4` à
  l'échantillon 752 et le conserve jusqu'à la fin de la capture.
  `DEEPEEL_SAT_WATCHW=002fa528:4` attribue les deux écritures au SH-2
  maître, PC `$06031EE4`, aux trames physiques 36 et 320. Les entrées
  voisines sont aussi réécrites. À vitesse normale, la même table
  contient d'autres valeurs invalides au moment de l'arrêt.
- Pour rejouer la sonde, définir `DEEPEEL_TASDB=$PWD/build/tasdb`,
  `DEEPEEL_SAT_CD_SPEED=4` et `DEEPEEL_SAT_WATCHW=002fa528:4`, puis
  lancer `build-lto/deepeel saturn explore CUE --tas BK2 --dsy-run
  output/ck-sync/watch.dsy3 --dsy-frames 2000 --dsy-no-image`.
  La vitesse ×4 sert à raccourcir l'essai. Le passage en jeu devra
  être vérifié à vitesse normale.
## Cause et correction

La deuxième copie par `$06031EBC` lit le port CD `$25818000` et
écrit 1876 octets à partir de `$002FA000`. La signature des octets
adjacents au pointeur permet de retrouver le secteur sur le disque :
FAD `$3CBC` (cinématique) au lieu de `$22FB` (table). Les deux
signatures commencent à l'offset brut `$52C` de leur secteur.

Le journal `cdlog` montre le triplet de commandes `48 11 48`
à l'arrêt de la cinématique. La pause (`11FF FFFF`) ne supprimait
que le temporisateur de fin. La livraison des secteurs de l'ancien
`Play Disc` restait programmée et repeuplait le sélecteur après son
vidage. Saturnus arrête cette livraison et demande un nouveau
`Play Disc` sur `$22D7`, dont le dernier secteur est `$22FB`.

Le correctif se trouve dans `m0boy/targets/saturn/runtime/saturn_cd.c`.
La commande Seek/Pause annule la lecture précédente et conserve les
secteurs déjà tamponnés jusqu'à leur suppression par le jeu.
Le test `saturn_cd` enchaîne la pause et le vidage du sélecteur. Il
contrôle le tampon après plusieurs périodes secteur, l'absence de
signal de fin de lecture et le FAD de la lecture suivante.

À vitesse normale, `desync timeline` à l'échantillon 673 montre
`E6 DA E5 09` avant correction et `00 2F 57 E4` après à l'offset
LRAM `$FA528`. Le nouveau rejeu réécrit la table correcte à la trame
physique 680. Dans la capture vidéo, le niveau « Betsy's Room »
est visible à l'échantillon 2800 et le personnage continue à avancer
jusqu'à 3500. Les images extraites de cette fenêtre sont réunies dans
`output/ck-sync/clockwork-normal.png`. La planche
`output/ck-sync/clockwork-avant.png` montre le fondu de la scène de
Betsy puis le noir jusqu'à l'arrêt du rejeu initial. Une seconde
capture sans vidéo avec le correctif final atteint 3000 trames.
Les sept premières commandes Play Disc après la cinématique ont les
mêmes arguments que chez Saturnus (journal
`output/ck-sync/play-disc-apres.txt`). Le rejeu complet de 50 667
trames reste à comparer pour mesurer la synchronisation à long terme.

```sh
deepeel desync timeline output/ck-sync/no-image.dsy3 /tmp/ck-fixed-1.dsy3 \
  --domain lram --range lram:0xfa528:0xfa52c --frame 673
deepeel desync image /tmp/ck-fixed-1.dsy3 2700-3500:100 '/tmp/ck-f1-%u.ppm'
```

Repères pour une prochaine session. Utiliser le journal CD pour
apparier les transitions plutôt qu'un décalage fixe lorsque les
lectures s'étalent sur des durées différentes. La capture DSY3
terminale permet de lire la pile du SH‑2 après un arrêt. Pour une
analyse au voisinage du VBlank, choisir `DEEPEEL_SAT_CAPTURE_LINE=254`
sur le rejeu m0boy. Cette option produit le même état DSY3 en chemin
rapide et avec la sonde de PC sur les dix premières trames vérifiées.
Les 16 tests Saturn de `build-lto` passent.
