# VDP Saturn : rendu moderne (plan et contexte de reprise)

Ce fichier est le contexte de reprise du chantier. Le mettre à jour à chaque avancée.

## Demande (25 décembre 2026)

Ajouter tout ce qui est possible sur les deux VDP ; chaque possibilité est optionnelle, activée par un réglage ; traiter
ce que le jeu peut relire ; utiliser Vulkan au maximum, en convertissant les méthodes de la console vers celles,
courantes et matérielles, d'un GPU. Générique pour tous les jeux. Commit et push à chaque étape.

## Où travailler

- Code : dépôt m0boy, `targets/saturn/video/` (`saturn_vulkan.c`, `saturn_vulkan_vdp1.h`, `saturn_vulkan_raster.h`,
  `shaders/`), fenêtre `targets/saturn/host/saturn_window.c`. Arbre de travail : `/run/media/m/Windows/nights/wt-hr`
  (branche `saturn-hires`, poussée sur `main`). Build : `/run/media/m/Windows/nights/bhr`.
- Doc du rendu : m0boy `targets/saturn/VIDEO.fr.md` (à lire avant tout).
- Doc Sega : `/run/media/m/Windows/deepeel-data/sega-docs/files/` (VDP1 `ST-013-R3`, `ST-013-SP1` ; VDP2 `ST-058-R2`).
- Tests : `ctest --test-dir bhr -R saturn` avec `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`. Tout nouveau
  shader est d'abord essayé en Vulkan logiciel (le GPU de la machine sert aussi à l'affichage).
- `export TMPDIR=/run/media/m/Windows/nights/win/tmp` avant toute compilation.

## Règle : ce que le jeu peut relire

L'image exacte du VDP1 (shaders de calcul, au point près) reste la seule que le SH-2 relit. Les effets ne touchent que
l'image agrandie, faite pour l'œil. Une option qui change le temps vu par le jeu est marquée « visible du jeu » : elle
est désactivée par défaut et peut casser la relecture d'un film.

## Déjà en place (avant ce chantier)

`SATURN_SCALE`, `SATURN_WIDE` (et `games/*.edits`), `SATURN_FILTER`, `SATURN_SMOOTH` (60 images/s), `SATURN_UPSCALE`,
`SATURN_QUALITY=max`, `SATURN_RASTER` (rastériseur matériel), `SATURN_FIXED` (shader de composition spécialisé),
`SATURN_VDP1_THREAD`.

## Proposition contre existant (vérifié dans le code)

Aucune idée de la proposition n'est retirée du plan sans avoir été comparée au code.

| Proposé | Existant | Reste à faire |
|---|---|---|
| VDP1 en haute résolution | complet (`SATURN_SCALE` jusqu'à ×8, rastériseur) | rien |
| RBG0 calculé à chaque point de sortie | **presque complet** : position au sous-point horizontalement (`gFine.x` dans `rotationCoords()`), interpolation entre deux lignes avec `SATURN_FILTER` | sans filtre, marches verticales ; coefficients « par point » lus au point entier ; rien en 704 points (n° 0) |
| Transparence au lieu du mesh | absent | n° 1 |
| Gouraud et mélanges sans paliers | **partiel** : 8 bits dans l'image agrandie (RVB) ; les codes de palette avec Gouraud restent arrondis à 5 bits, les taux du VDP2 ont les 32 crans que le jeu programme | rien d'utile au-delà |
| Anticrénelage et filtrage | **partiel** : filtre bilinéaire et passe de contours (`SATURN_FILTER`, `SATURN_UPSCALE`) ; ni mipmaps, ni anisotropie, ni anticrénelage des sols | n° 4 et 6 |
| Écran large | **partiel** : `SATURN_WIDE`, au plus 80 points par côté (512 colonnes du tampon VDP1) ; le code du jeu n'est retouché que pour NiGHTS | au-delà de 16:9 et autres jeux (n° 10 bis) |
| 60 images/s | **partiel** : `SATURN_SMOOTH` interpole formes, défilements et rotations | n° 7 |
| Sommets précis et perspective | absent | n° 11 |
| Distance d'affichage | absent | n° 10 |
| Moins de ralentissements | absent | n° 9 |

## Options à ajouter, dans l'ordre

| # | Option | Réglage | Méthode GPU | État |
|---|---|---|---|---|
| 0 | RBG0 et RBG1 : finir le sous-point (vertical sans filtre, coefficients par point, 704 points) | `SATURN_ROTATION=fine` | composition | **fait** pour le vertical sans filtre et les coefficients par point (m0boy) , et les modes 704 points |
| 0 bis | Fonds du VDP2 composés à ×2 au plus, sprites à l'échelle complète | `SATURN_VDP2_SCALE` | composition | **fait** (m0boy) |
| 1 | Tramage « mesh » rendu en vraie transparence | `SATURN_MESH=alpha` | deuxième cible de rendu (MRT), mélange à la composition | **fait** (m0boy, vérifié sur NiGHTS) |
| 2 | Filtres d'écran : lignes de balayage, masque CRT | `SATURN_CRT` | passe finale (`present.frag`) | **fait** (m0boy : 1 lignes, 2 lignes et masque ; vérifié en Vulkan logiciel) |
| 3 | Mode de présentation (synchro verticale) | `SATURN_VSYNC` | `VkPresentModeKHR` | **fait** (m0boy : synchro par défaut, `0` la coupe, `mailbox`) |
| 4 | Textures du VDP1 en images GPU : échantillonneurs, mipmaps, anisotropie | `SATURN_TEXTURES=gpu` | cache d'images indexé par le contenu de la VRAM et la palette | à faire |
| 5 | Export et remplacement de textures (packs HD) | `SATURN_TEXDUMP`, `SATURN_TEXPACK` | l'export ne dépend pas de 4 | **export fait** (`SATURN_TEXDUMP`) ; chargement de packs à faire |
| 6 | Anticrénelage des sols lointains (RBG0) et des bords | `SATURN_AA` | suréchantillonnage à la composition ; le MSAA ne convient pas aux codes de palette | **partiel** : suréchantillonnage à la passe finale (m0boy) quand `SATURN_SCALE` dépasse la fenêtre ; s'affiche, gain visuel pas encore comparé sur une même image ; sols RBG0 à la composition à faire |
| 7 | 60 images/s : interpoler aussi Gouraud, palettes, défilements par ligne, coefficients de rotation | `SATURN_SMOOTH` | | **partiel** : formes, défilements (dont par ligne), rotations, **Gouraud** et **palettes en fondu** (26 décembre) |
| 8 | Désentrelacement | `SATURN_DEINTERLACE` | composition | **partiel** : tissage des deux champs, image agrandie comprise |
| 9 | Budget de temps du VDP1 et des SH-2 (moins de ralentissements) | `SATURN_OVERCLOCK` | machine, **visible du jeu** | **fait** dans le port (m0boy) : `SATURN_OVERCLOCK=100..1000` |
| 10 | Distance d'affichage : reconnaître la limite en Z de la SGL (`slWindow`) | retouches `.edits` génériques | recompilation, **visible du jeu** | à étudier |
| 10 bis | Écran large au-delà de 16:9 et pour d'autres jeux que NiGHTS | `SATURN_WIDE`, `.edits` | tampon agrandi plus large | à étudier |
| 11 | Sommets au sous-point et correction de perspective | | demande les valeurs de la projection, côté SH-2 | à étudier |
| 12 | Composition du VDP2 par le pipeline graphique au lieu du calcul | | à mesurer avant de convertir | à étudier |

## Notes de conception

### 1. Mesh

Les points d'une forme mesh vont dans une deuxième série de couches de l'image agrandie (même tableau d'images, couches
suivantes) ; toute autre forme, un effacement ou une écriture du bus les vide. La composition mélange à 50 % ce point
avec ce qui est visible dessous (sprite ou fond du VDP2), selon la priorité du sprite. Les codes de palette restent
exacts puisqu'ils ne sont résolus qu'à la composition. Demande `SATURN_SCALE` à 2 ou plus, avec le rastériseur.

## Performances

Référence : `AUDIT-PERF-2026-12-25.fr.md`. Ne pas régresser ; priorités : cache de pipelines, composition VDP2, son.

## Binaire recompilé : leviers restants

Les vrais leviers restent ceux du recompilateur. Aucun n'est commencé (26 décembre 2026) :

| Levier | État |
|---|---|
| Compter le temps seulement aux retours de boucle | à faire |
| Traduire par fonctions entières | à faire |
| Résoudre les adresses à la traduction | à faire |
| Garder la mémoire dans l'ordre du PC | à faire |

Aujourd'hui, on est à environ 43 instructions PC par instruction SH-2, dont 8 pour le code généré (mesure sur Burning
Rangers, observation de l'outil, antérieure aux raccourcis qui ont retiré 16 % des instructions). L'essentiel du coût est
donc autour du code : périphériques, accès mémoire et aiguillage. C'est là que doit porter l'effort si la priorité est le
binaire final plutôt que la couverture.

L'audit du même jour ([AUDIT-RECOMPILATION.fr.md](AUDIT-RECOMPILATION.fr.md)) corrige ces priorités : compter le temps aux
retours de boucle vaut environ 0,3 à 0,6 instruction et la mémoire dans l'ordre du PC moins de 0,5. Les gains principaux sont
ailleurs : bus des périphériques, attente de l'esclave, lectures de registres, aides mémoire, aiguillage.

## Portage natif total : objectif et synchronisation (demande du 26 décembre 2026)

Demande : une recompilation native totale, comme si l'auteur avait porté ses sources ; synchronisation à la trame ou à la
ligne, selon le matériel d'origine (timer, IRQ, évènement) ; DMA et autres périphériques gérés nativement.

**Aujourd'hui** (`saturn_port_core.h`) : le code généré consomme un budget de cycles, vérifié aux têtes de boucle. Le
budget va jusqu'au prochain évènement (fin de ligne au plus, timer, CD, SMPC). Un accès à un périphérique remet d'abord
les périphériques à l'heure. Les deux SH-2 alternent tous les 256 cycles quand ils travaillent tous deux. Les IRQ sont
prises entre deux régions. Les boucles d'attente reconnues sautent à l'évènement. DMA, VDP1 et VDP2 sont déjà exécutés
par le runtime et le GPU.

**Cible « portage »**, à côté du mode fidèle :
1. une fonction C par fonction du jeu, registres en variables locales, appels directs ;
2. plus de comptage de cycles dans le code : le temps n'avance qu'aux attentes (VBlank, HBlank, fin de DMA, drapeau de
   l'autre SH-2) et aux accès aux registres qui en dépendent ;
3. adresses de registres connues à la traduction remplacées par un appel natif direct (DMA = copie immédiate et IRQ de fin
   à la trame ou à la ligne) ;
4. IRQ délivrées aux retours de boucle et aux attentes ; granularité ligne seulement si le jeu emploie le HBlank.

Ce qui reste nécessaire : gardes sur le code chargé ou modifié en RAM, aiguilleur pour les sauts indirects non résolus,
synchronisation des deux SH-2 à leurs drapeaux, et la couverture pour le code jamais vu.

## Journal

### Intégrations des agents (26 décembre 2026)

- **Correction :** le double entrelacé ajouté plus haut ne s'appliquait pas quand le GPU dessine le VDP1 (le défaut en
  fenêtre) : ces listes y étaient dessinées en pleine hauteur. Elles restent désormais en logiciel, et le tissage agit aussi
  sur l'image agrandie (sprites deux fois plus gros horizontalement qu'un sprite agrandi). Non essayé sur un jeu.
- Bus trouvé par page et accès larges : **-7,7 %** d'instructions hôte sur 12 000 trames de Burning Rangers (observation de
  l'outil).
- 68000 : tout encodage illégal prend son exception (vecteurs 4, 10, 11) au lieu d'arrêter le processeur. Privilège et
  erreur d'adresse restent non modélisés.
- `sg1000_generated_sources_reference` échoue ; aucun changement récent ne touche la SG-1000, référence à revoir.
- Audit des autres recompilateurs : [AUDIT-RECOMPILATEURS.fr.md](../../AUDIT-RECOMPILATEURS.fr.md).

### Désentrelacement et export de textures (26 décembre 2026)

`SATURN_DEINTERLACE` : en double densité avec `FBCR.DIE`, le rendu garde les lignes du champ précédent et les tisse avec
celles du champ affiché. **L'image agrandie (`SATURN_SCALE`, `SATURN_WIDE`) n'est pas tissée** ; aucun traitement du
mouvement (effet de peigne) ; non essayé sur un jeu.

`SATURN_TEXDUMP=<répertoire>` : chaque texture VDP1 distincte écrite une fois, en PNG RGBA, nommée
`<empreinte>_<L>x<H>.png` (modes de couleur 0 à 5). Les couleurs sont celles du moment de la commande. Non essayé sur un
jeu ; les images produites sont des données du jeu et ne vont dans aucun dépôt.

### Double entrelacé du VDP1 (26 décembre 2026)

Le VDP2 était déjà composé à pleine hauteur, mais le VDP1 ignorait `FBCR.DIE` : avec `DIE=1`, seules les lignes du champ
choisi par `DIL` sont dessinées, dans un frame buffer de demi-hauteur (manuel VDP1, ST-013-R3). C'est fait dans le
rasteriseur logiciel, qui remplace le GPU dans ce mode, et vérifié par `saturn_vdp1_interlace_test`. Le temps de dessin
n'est pas modifié dans ce mode (pas de mesure de référence). Aucun des jeux à disposition n'a été vérifié comme
l'employant. Le désentrelacement (élément 8, garder les deux champs) reste à faire.

### Budget de temps et rotation en 704 points (26 décembre 2026)

`SATURN_OVERCLOCK=pourcentage` donne plus de temps au VDP1 et aux SH-2 dans le port natif (pas dans l'interpréteur
fidèle). Essai : la même liste VDP1 finit en deux fois moins de lignes à 200. Visible du jeu : effet non essayé sur un jeu.
`SATURN_ROTATION=fine` agit aussi en 704 points : sur 40 scènes, image normale inchangée, 5 images agrandies changées.

### Palettes dans les images intermédiaires (26 décembre 2026)

Couleurs de 15 bits seulement : une entrée restée stable deux trames puis modifiée d'au plus 4 niveaux par composante est
montrée à mi-course (un fondu) ; un changement plus grand (cycle de palette) et une couleur qui change à chaque trame
ne sont pas mélangés. Vérifié par `saturn_smooth_test`, pas encore jugé à l'œil.

### Gouraud dans les images intermédiaires (26 décembre 2026)

Avec `SATURN_SMOOTH`, une forme reconnue d'une trame à la suivante reçoit dans l'image intermédiaire la moyenne de ses
quatre couleurs Gouraud, composante par composante. Vérifié par `saturn_smooth_test` ; pas encore jugé à l'œil sur un jeu.

### Rotation hors plan, mode 1 (26 décembre 2026)

Le rendu logiciel rendait transparent tout ce qui sort d'un plan en rotation, y compris en mode 1 (`3A`), où le
matériel répète le caractère de `OVPNRA`/`OVPNRB` : le shader le faisait déjà. Corrigé dans m0boy ; 1 230 scènes
aléatoires concordent entre rendu logiciel et Vulkan.

### Rotation au sous-point (26 décembre 2026)

`SATURN_ROTATION=fine` (compris dans `SATURN_QUALITY=max`). Test GPU du VDP2 en Vulkan logiciel, ×3, 40 scènes
aléatoires : image normale inchangée partout, image agrandie changée sur 5 scènes. Gain visuel non comparé sur un jeu.

### Filtre CRT et synchro (26 décembre 2026)

`SATURN_CRT=1` (lignes de balayage) ou `2` (avec masque à trois colonnes), seulement quand la fenêtre donne au moins
deux rangées par ligne de la machine. Essai sur Burning Rangers : luminosité moyenne 67 et 65 contre 75 sans filtre.


- 25 décembre : plan écrit après relecture de `VIDEO.fr.md` et des shaders.
- 25 décembre : audit des performances. Mesh codé dans m0boy (`SATURN_MESH=alpha`), 31 tests Saturn passés et validation
  Khronos sans message ; image agrandie pas encore vérifiée à l'œil, non commité à ce stade.
- 25 décembre : mesh vérifié à l'œil sur NiGHTS en ×3 (traînées lumineuses), commité et poussé. Coût mesh éteint : nul ;
  allumé : environ 2 % sur la composition. Suite : cache de pipelines sur disque, puis composition VDP2.
- 25 décembre : cache de pipelines (`VkPipelineCache` sur disque) essayé, non commité (modification locale dans `wt-hr`) :
  `build` reste à environ 40 s sur 42 aux trois lancements avec le cache de Mesa désactivé. Cause non trouvée.
- 25 décembre : `SATURN_VDP2_SCALE` fait, poussé. Qualité max : 69 s → 50 s (6 000 trames, shader spécialisé prêt).
  Shader général à finesse égale : environ 7 % plus lent qu'avant. `SATURN_VRAM=local` : 3 à 7 %.
- Cause du coût de composition, état : (a) le shader spécialisé arrive trop tard (2,5 s par combinaison) et le général est
  1,3 à 1,7 fois plus lent, établi ; (b) mémoire cachée par le processeur, mineur ; (c) reste non expliqué : le spécialisé
  lui-même coûte environ 1,3 ms par image de 0,7 million de points. À faire : chronométrer chaque étape du shader en la
  neutralisant. Le cache de pipelines propre, essayé, est retiré (rien de prouvé).
- 25 décembre : **shader spécialisé prêt dès le premier lancement**, poussé. La compilation prenait 3,4 Go et plus d'un
  passage à cause d'un `switch` de 47 cas recopié à chaque lecture de registre ; 290 Mo et 3 s maintenant. Premier
  lancement, 6 000 trames : qualité max 81 s → 48 s, ×3 38 s → 31 s. Réglages gardés par jeu et compilés au démarrage.
  Toujours ouvert : le coût du shader spécialisé lui-même (chronométrer ses étapes).
- 25 décembre : goulets du compositeur mesurés par ablation (×3, 2 500 trames, composition GPU) : total 2,96 s, fonds 2,6,
  dont recherche dans la carte 1,8 et texel et palette 1,2 (les coûts se recouvrent) ; sprites : rien. Droits d'accès VRAM
  sortis du calcul par point, poussé : environ 2,1 s. **Pistes de structure restantes** : (1) chercher la case de la carte
  une fois par case de 8 × 8 et non par point ; (2) valeurs d'une ligne (défilement, zoom, tables, couleurs de fond)
  calculées une fois par ligne ; (3) textures du VDP2 en images GPU ; (4) pipeline graphique, un plan par fond.
- 25 décembre : même travail sur le shader général (×3, 2 500 trames) : 4,35 s au départ, fonds 3,6, carte 2,0, texel 1,6,
  calcul de couleur 0,5, position 0,2, droits 0,1, fenêtres 0. Divisions remplacées par des décalages (0 à 7 %) et mémoire
  vidéo dans le tas du GPU (8 %), poussé : environ 3,8 s. Le reste vient de la lecture des réglages à chaque point et des
  branches génériques : c'est ce que la spécialisation supprime, et elle couvre déjà plus de 90 % des images au premier
  lancement. Aller plus loin demanderait des descripteurs de fond préparés par image.
- 25 décembre : la recherche « une case de 8 × 8 à la fois » est devancée par plus simple : **un point de fond par point
  d'écran quand l'image est la même** (`fixed_unit`, `SATURN_VDP2_AUTO=0` pour comparer). Utenyaa et 240p : composition
  3,0 → 0,7 s ; NiGHTS 6 000 trames : 756 images sur 5 720 seulement, 5,5 → 4,6 s au 3e lancement, total 29,4 → 27,8 s.
  Découpe de la recherche (×3) : lecture du nom 0,2 s, décodage et case 0,5 s, plans et adresses 0,5 s.
  Audit de la partie complète (×3, GPU) : composition 4,6 s, dessin VDP1 3,6 s (4 234 lots, 1,18 M de formes), copie vers
  la fenêtre 2,6 s (tampon → image → fenêtre), effacement VDP1 0,6 s, image agrandie 0,4 s. **Ensuite** : dessin VDP1
  (pas encore ablaté) ; écrire l'image directement dans celle de la fenêtre ; rotation (RBG0), qui empêche ×1 sur NiGHTS.
- 25 décembre, les trois pistes (NiGHTS 6 000 trames, ×3, 1920×1080) : **fait** fonds plats cherchés une fois par point
  d'écran sous un plan en rotation (`UNIT`, composition 3,15 → 2,9 s à 1280×960) ; **fait** une seule passe jusqu'à la
  fenêtre (`present.frag`, copie 2,6 → 0,9 s, agrandisseur `upscale.comp` supprimé) ; **mesuré, non fait** : le « dessin
  VDP1 » de 4 s est le dessin natif en compute (copie fidèle relue par le jeu), l'image agrandie ne coûte que 0,1 à 0,4 s.
  Le sauter gagnerait 1,4 s sur 25,6 (5,5 %) ; il faudrait le refaire à la demande (relecture du framebuffer, états
  sauvegardés, images non agrandies), donc conserver et rejouer les lots. Total de la partie : 27,8 → 25,6 s.
- 25 décembre, dessin VDP1 : effacements natifs en remplissages matériels (0,66 → 0,34 s, au point près) ;
  `SATURN_VDP1_NATIVE=gpu` (option, non par défaut) : plus de dessin natif en compute, l'image native est lue sur l'image
  matérielle à la demande ; 25,5 → 23,6 s, affichage identique, mais le jeu relit des points différents sur les textures
  déformées. **Reste** dans le mode exact : le compute lui-même (4,2 s), non retouché.
- 25 décembre, tracé en compute : tuiles de 4 points et sous-groupes de 32 demandés pour ce seul shader : 4,0 → 2,9 s
  (6 000 trames), mêmes points. **Restent** dans ce tracé la mise en place des rangées répétée par tuile et la divergence
  entre formes ; les pistes sont le calcul asynchrone (file de calcul à part) et le rejeu à la demande des listes.

### 10. Distance d'affichage de NiGHTS (25 décembre 2026)

- **La piste `slWindow` ne vaut pas pour NiGHTS** : des routines 3D de la SGL (recherche des objets de `libsgl.a` 3.02j par
  morceaux de 16 et 32 octets dans le disque et la mémoire), seules la table d'arc tangente et le pilote son s'y trouvent ;
  le jeu a son propre moteur. La méthode (découper les objets COFF, chercher les morceaux) vaut pour tout autre jeu.
- Les limites de profondeur des modèles 3D sont deux variables, `GBR+0x310` (sommets) et `GBR+0x314` (objets), GBR =
  `0x060ffc00`, en 16.16 ; chaque scène les écrit (672 à 768 unités observées dans les niveaux, 1536 et 16000 ailleurs).
- `SATURN_FAR=N` (pour cent, port natif) les multiplie à chaque écriture, par 7 retouches de `games/nights.edits`
  (27 en tout avec l'écran large). Générique côté moteur (`port_far`), les adresses sont propres au jeu.
