# Sega Rally Championship Europe — plan permanent de reprise

**Pause du 28 décembre 2026 en cours d’étape 1. Reprendre le calage Saturnus.**

Reprise du 28 décembre sous `/run/media/m/Windows/nights/rally-step1-xZtb`.
Captures continues jusqu’à 1956 contre 2650. Au seuil strict, dernière
image commune à 1584. Les rapprochements ultérieurs dépendent du seuil
et de la fenêtre. Voir le journal et les traces ncheck/echeck.

Les sondes [INTBACK et CD](../../../tools/saturn_ref/IO.fr.md) sont disponibles.
Les 373 rapports à trame égale dès 1584 concordent jusqu’à 1956. Le décalage
des livraisons CD atteint sept trames sur 1250–1956. Voir le journal et
`output/rally-io/check.log`.

Diagnostic 4ca3b021, traces sous `/run/media/m/Windows/nights/rally-seek-g0de`
et `output/rally-seek`. Recherche de 0x1c14 commune à 1323 puis sortie à
1325, livraison à 1325 contre 1326. Changements de plus de la moitié
des cellules à 1653/2261 puis 1789/2390. Décaler les traces seules
désaligne le bouton B. Voir le journal pour les seuils et commandes.

Rejeu du 28 décembre sous `/run/media/m/Windows/nights/rally-pad-jo6z`,
contrôles dans `output/rally-pad-jo6z`. Huit neutres avant B à 2234.
Les 373 rapports concordent à +608. Transitions à 1653/2261 et
1789/2398 (+608 puis +609). À 5 %, le second lot ne fournit que
235/256 rapprochements, à 1 % seulement 22. Conserver cette bande.

Reprise 19c02a48 sous /run/media/m/Windows/nights/rally-next-qHan.
Sur 1957–2200, 244 rapports à +608. Transition 1995/2604 à +609.
À 25 %, 244 images rapprochées à +609. À 5 et 1 %, 240 à +607.
Les 85 images Saturnus recapturées sont identiques (domaine image).

Contrôle local du 28 décembre : à +608, 60/60 rapports identiques sur
2141–2200. Depuis 2171, +609 diverge à 2171 et +607 à 2172. Garder
+608 pour les entrées. Remonter Windows sous /run/media/m/Windows
pour accéder aux témoins et refaire la comparaison des images.

Reprise 19c02a48 sous /run/media/m/Windows/nights/rally-align-I0Wp,
contrôles dans output/rally-align-I0Wp. Recouvrements identiques entre
rejeux. 867 rapports concordent à +608 jusqu’à 2450. À +607 vidéo,
70 images consécutives passent le seuil de 1 % de 2141 à 2210.
À 5 %, dernier rapprochement à 2212. Voir le journal pour les transitions.

Contrôle focus.sh sous output/rally-align-I0Wp : à 2211, aucun
décalage de +607 à +611 ne passe à 1 %. Les cinq pics coïncident
à +609 mais chaque paire échoue à 35 %. Entrées identiques à +608,
aucune recherche ni livraison CD observée sur 2190–2450.

WRAM, sortie locale output/rally-ram-UgX0. À +608 sur 2190–2220,
31 images par moteur reproduites, 31 rapports identiques. Écarts dès
2190. Parmi les octets égaux à 2210, 147 divergent sans interruption
de 2211 à 2220. Première plage +c106d..+c1079 (deux octets).
Leur rôle reste inconnu. Voir le journal pour la sonde en fenêtre.

Reprise 8971642d, output/rally-write-ldnO. Les changements des quatre
mots à 060c106c viennent du bloc maître f9411 (PC de bloc 06018bb0).
Valeurs distinctes dès 2190, cadence différente dès 2193/2192 à +608.
À 2211, ni +607 ni +609 ne rétablit le premier mot.

Reprise 7284b86e, output/rally-src-2Vz6. Sur 2100–2220, le bloc
06018bb0 copie quatre mots lus via r10–r13. Premier écart de valeur
à 2108 à adresse égale (060d8030), premier écart de pointeur au
douzième appel (2123/2122). Voir les contrôles au journal.

Reprise f0a7bd85, output/rally-prod-Ly45. À 2108, même troisième
écriture du PR 0601994c à 060d8030. Le produit signé r1 × r3 donne
−88 et −87 dans sa moitié haute. r1 identique, r3 différent dès 2100.

Reprise cca27d39, output/rally-div-Rv1o. Aux cinq trames paires de
2100 à 2108, r4 et r7 concordent. Les valeurs à 060d105c et 060d104c
diffèrent déjà avant le produit. Le diviseur diffère avant la division.
Voir le journal pour le filtrage des appels et la cadence.

Reprise 078d3c99, output/rally-depth-owz2. À 2108 les deux stores
06017e48 du PR 0601c734 ont le rang 12 et l’âge zéro. Sur les cinq
trames paires, résultat moins r5 identique aux deux adresses. L’écart
est déjà présent dans r5 lu à la destination.

Reprise a0caaae1, output/rally-copy-P6Qi. À 2108 au rang 12 du PR
0601c72c, les deux écritures complètes recopient des valeurs déjà
différentes depuis 060d101c et 060d102c. Pointeurs identiques.
Voir le journal pour le PC du slot de retour et les contrôles.

Reprise a0caaae1, output/rally-parent-6qfM. Les dernières écritures à 060d101c et 060d102c viennent de
06017e48 (PR 06017e28) dans les deux moteurs ; leurs résultats diffèrent. r2 et r3 sont vérifiés aux cinq trames
paires 2100–2108.

Prochaine action vérifiable en étape 1 : suivre avec desync les dernières écritures aux entrées du produit avant le
store de 2108, le vecteur 06001fe0–06001fe8 et la ligne de matrice 060d1010–060d1018 (puis 060d1020–060d1028), et
dire lesquelles diffèrent d'abord. Conserver ref8 et +608 pour les pads, hors campagne. Attendre l'appariement en
course avant l'étape 2.

Lire ce fichier et la dernière entrée Rally du [journal](JOURNAL.fr.md) avant toute reprise.
À chaque étape, inscrire au journal les révisions, commandes exactes, paramètres, captures,
résultats, tests et écarts. Actualiser ici le statut, les preuves et la prochaine action vérifiable,
puis **faire une pause**, même si l’étape reste bloquée. Une seule étape par session.

## Base et données à préserver

Audit statique sur les références Git locales `m0boy origin/main` **1c1ed20c** et
`memscan origin/master` **2cdf12db**. Les branches de travail au moment de l’audit
(`86d78b47` et `ee9f2fa6` respectivement) divergent et ne contiennent pas ces commits.
Pour les essais, partir des branches distantes dans des arbres isolés et vérifier
`git -C ../m0boy merge-base --is-ancestor 1c1ed20c HEAD` et
`git merge-base --is-ancestor 2cdf12db HEAD` depuis la paire retenue.

Sous `/run/media/m/Windows/nights`, conserver intégralement `rally/camp2` et ses acquis.
Le projet `rally/camp2/scout/project` est régénéré. Corriger le rendu dans m0boy,
la fenêtre dans la pile commune et les outils de diagnostic dans deepeel.
Construire et écrire les traces en dehors de la campagne. Garder le binaire jouable témoin.

Rejeu vérifié à l’étape 1. Isoler aussi les fichiers de couverture en conservant le nom du CHD pour réutiliser son cache :

```bash
root=/run/media/m/Windows/nights
disc='/run/media/m/Windows/roms/saturn/Sega Rally Championship (Europe) (Made in EU).chd'
run=$(mktemp -d) || exit 1
cp "$root/rally/race.nvram.start" "$run/race.nvram" || exit 1
ln -s "$disc" "$run/${disc##*/}" || exit 1
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy LP_NUM_THREADS=4
export DEEPEEL_SATURN_MAX_FRAMES=5640 DEEPEEL_SATURN_CAPTURE_PREFIX="$run/race"
export DEEPEEL_SATURN_CAPTURE_FRAMES=1,1000,2000,3090,3500,4000,4500,4900,5012,5013,5100,5200,5321,5322,5400,5500,5568,5569,5639
SATURN_WINDOW_PADS="$root/rally/race.pads" SATURN_PORT_PACE=100 SATURN_WIDE=0 \
SATURN_ORDER_HOLD=0 SATURN_SMOOTH=0 SATURN_SCALE=1 \
"$root/br/rally-native/saturn_host" "$run/${disc##*/}" --window --nvram "$run/race.nvram"
```

Le programme réécrit la NVRAM à la sortie. Ne jamais lui passer l’original.
Empreintes SHA-256 relevées à l’étape 0 :

```text
d4905a650ee11b5dc24126922624889564b4408f449de5fcc0ced52cf560d39c  race.pads
55959a578c6681896208e1a3ff572586eee90ce5a0f07a3a8b209abc0e6d99af  race.nvram.start
```

## 0 · Audit terminé

Le CHD indiqué par `saturn_disc.cmake` existe. Comparaison par
`git -C ../m0boy show 1c1ed20c:targets/saturn/$f | cmp - "$root/rally/camp2/scout/project/$f"`
réussie pour les trois fichiers ci-dessous. Cela ne date pas le binaire.
Les observations visuelles viennent du journal de 2cdf12db. Aucun rejeu ni diagnostic
de divergence effectué pendant cet audit.

- **Spectateurs.** Dans `runtime/saturn_vdp.c`, avant lecture de liste, l’appel à
  `saturn_vdp1_order` peut réécrire en VRAM les commandes selon les images précédentes
  (`runtime/saturn_vdp1_order.h`, option désactivée par défaut). Le garder désactivé.
  Le parcours avance de 32 octets ou suit CMDLINK, appel et retour selon CMDCTRL.
  L’ordre des adresses ne suffit donc pas. Logiciel et Vulkan partagent cette entrée.
  L’accord rapporté entre les quatre modes laisse ouverts un écart de liste produite,
  de moment de lecture, de dessin ou de composition. Aucune inversion prouvée.
- **Piste.** `video/shaders/vdp1_raster.vert` construit le contour agrandi indépendamment
  du tampon lu par la machine. Le correctif 1c1ed20c étend chaque bord avec un éventail
  aux coins. Le journal rapporte une amélioration à ×4 et 13 images témoins inchangées
  en logiciel et ×1. Il reste à séparer les interstices entre primitives des pixels
  rejetés dans une primitive. Une égalité du tampon natif ne valide pas la HD.
- **Capture.** `host/saturn_window.c`, fonction `capture_frames`, écrit explicitement
  le fichier GPU en 320 × 224 et tente aussi une sortie `-x<échelle>-<trame>.ppm`
  aux dimensions retournées par `saturn_vulkan_enlarged` si agrandissement, marge ou
  lissage. Vérifier séparément la présence de cette sortie et le cadrage du GPU.

## 1 · Mesures du 28 décembre 2026

- Sorties locales dans `output/rally-step1.zRm4`. `c.dsy` et `d.dsy` pour le
  logiciel, `cgpu.dsy` et `dgpu.dsy` pour Vulkan. Deux parcours de 5 640 entrées,
  19 images de contrôle sur chacun, toutes identiques entre répétitions du même rendu.
  Le fichier GPU réduit ne sert pas au repérage des bords.
- Le [convertisseur](../../../tools/saturn_ref/window_pads.py) traite cette bande
  numérique et cette NVRAM formatée vide. Saturnus démarre sur BIOS réel.
  Sur le démarrage (`boot.scr` contre `start600.scr`), 600 trames neutres donnent
  51/64 échantillons communs selon `desync screens` aux seuils par défaut.
  Le pas de 25 et les changements de décalage interdisent de déduire une
  correspondance exacte pour la course.
- Repères natifs dans `finish.dsy` (logiciel 352 × 256, origine supérieure gauche,
  bornes incluses). Chercher les occultations sur les panneaux de gauche
  x=0–125, y=116–153 et de droite x=222–351, y=116–153, trames 5080–5130
  par pas de 5. Piste et crête à l’horizon, trames 5000–5050 par pas de 5,
  x=110–245, y=95–147. Ce sont des zones à contrôler. Les petites fentes
  elles-mêmes restent à mesurer à ×4 à l’étape 4.
  Exemple de lecture depuis le dossier des sorties :

  ```bash
  ../../build/deepeel desync image finish.dsy 5080-5130:5 'barriere-%u.ppm' --width 352 --height 256
  ```

**Contrôle à l’arrivée non concluant.** `finish.dsy` (64 images natives) et
`ref600.dsy` (841 images Saturnus de 5400 à 6240) sont lisibles. Dans
`comparison.log`, aucune des cinq phases au pas de 5 ne fournit de segment commun
avec les trames natives 5000–5145. Il n’y a donc aucune paire validée pour les
barrières. Ne pas attribuer cet échec au VDP1.

## Étapes et critères de sortie

1. **Établir le témoin.** Rejouer deux fois, vérifier le chargement de la sauvegarde et
   la correspondance entre entrées et trames vidéo. Fixer une séquence de dépassement
   des barrières et une de piste lointaine avec trames et rectangles. Préparer Saturnus
   avec même disque, région, sauvegarde et entrées. Vérifier la compatibilité des formats
   de pads et de NVRAM et l’alignement après démarrage. Livrer deux captures DSY
   comparables et une mesure de répétabilité via [desync](../../DESYNC.fr.md).
   Si un adaptateur manque, le documenter et rester à cette étape.
2. **Localiser l’occultation.** Comparer par `deepeel desync` l’image puis le tampon
   publié (`DEEPEEL_SAT_DSY_VDP1_FB=1`, [guide Saturn](SYNC.fr.md)), en tenant compte
   de l’échange des tampons. Pour le premier pixel litigieux, identifier les commandes
   qui le couvrent dans l’ordre exécuté, leurs coordonnées locales, clips, transparence
   et dernière écriture. Si les listes divergent, remonter aux écritures SH-2/DMA et
   au départ du dessin. Si seul le composite diverge, examiner les priorités VDP2.
   Si Saturnus concorde, documenter cette concordance avant toute retouche.
3. **Valider le verdict VDP1.** Confronter la cause aux oracles et à la documentation
   matérielle. Si l’écart est établi, ajouter un test synthétique et corriger le premier
   mécanisme fautif. Repasser la séquence avant, pendant et après en interprété et
   natif, logiciel et Vulkan. Consigner aussi un verdict sans modification si justifié.
4. **Fentes HD.** Capturer hors marges à ×1, ×2 et ×4. Vérifier que desync traite
   la sortie agrandie à ses vraies dimensions, l’étendre au besoin. Comparer à échelle
   égale avant/après et contrôler le natif séparément. Isoler un couple de quads
   voisins, vérifier contour, triangulation, clips et rejets du fragment. Créer un test
   de jointure sur fond contrasté, mesurer les pixels découverts et les débordements.
   Revalider les témoins historiques disponibles et lancer
   `ctest --test-dir build -R 'saturn_vdp1_gpu|saturn_smooth' --output-on-failure`
   dans la construction m0boy avec tests activés.
5. **Marges.** Comparer 0 et 16:9 à échelle constante. Distinguer une primitive absente
   de la liste d’un rejet par découpage ou d’un fond VDP2 manquant. Vérifier chaque
   bord et l’identité de la zone centrale. Documenter les limites de visibilité du jeu.
6. **F5.** Vérifier les fichiers GPU et agrandi pour chaque configuration, y compris
   la hauteur réellement affichée en Europe. Tester dimensions et quatre coins contre
   la présentation. Préserver la capture de référence DSY et la fenêtre commune.
7. **Campagne.** Sur une sortie isolée, comparer arguments, environnement et cadence
   au témoin jouable. Rechercher notamment `--mute`, initialisation audio, remplissage
   du tampon et temps CPU par poste (collecte, exécution, affichage). Mesurer sur le
   même intervalle les images/s et échantillons joués avant/après. Vérifier que la
   collecte fonctionne toujours. Les ~5 images/s et le silence restent à reproduire.

Toute divergence passe par `deepeel desync`. Si une analyse manuelle s’avère nécessaire,
ajouter et commiter dans la même étape le diagnostic générique testé sur la capture réelle.
Ne jamais versionner le disque, la sauvegarde ou les captures du jeu.
