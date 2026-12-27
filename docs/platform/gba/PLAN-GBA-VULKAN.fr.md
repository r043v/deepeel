# GBA — optimiser le rendu et le porter sur Vulkan

**Reprise du 27 décembre** — [V35](JOURNAL.fr.md#v35) sur l’archive m0boy
`4c71848e` avec V1 à V10 puis V15 à V31. Tous les jalons V1 à V35 sont
démontrés dans l’arbre de travail memscan (non commité) : choix
`--video soft|vulkan|compare` dans deepeel, ressources vidéo hors instantanés
et fourches, corpus `fix_gba_video.gba` et diagnostics. Décision : SDL reste
le défaut et Vulkan explicite ; le filtre V23 reste expérimental et le SIMD
SSE2 sous macro.

Provenance à ne pas confondre : `m0boy origin/main` contient la vidéo GBA
amont V1–V5 (`1403e343`, `52c7588b`, `66bc4c5f`), mais pas V6–V32 ;
`m0boy main` du checkout local est resté à `b4c4baf2` ; deepeel compile la
copie vendoriée `src/mach/gba_video/` (V1–V5 amont + V6–V32). Lire le
[contexte permanent GBA/GP32](../gp32/PLAN.fr.md#contexte-permanent) et le
[plan GBA](PLAN.fr.md) pour la réconciliation et la suite partagée. Limite
connue : la capture GPU est mono-machine (`--jobs 1`), les clones
multi-travailleurs ne passent pas par `video_setup`.

**État au 26 décembre 2026.** Le rendu actuel est logiciel. Le premier
livrable Vulkan doit produire les 38 400 couleurs de la trame à partir de
l'état vidéo GBA. Le GPU décode les tuiles, échantillonne les fonds et les
objets, applique les fenêtres et compose les effets. Envoyer au GPU une
image déjà calculée par le CPU ne valide que la présentation.

## Point de départ et budget

Sur Super Mario Advance 2, 300 trames AOT, 22 670 535 instructions invitées,
aucun repli, le [journal ARMv4T](../gp32/ARMv4T.fr.md) donne ces compteurs Linux
pour le parcours entier, périphériques compris.

| Étape | Instructions x86 | x86 par pas ARM ou Thumb |
|---|---:|---:|
| Avant la passe | 1 894 513 123 | 83,57 |
| Séquences et préchargement groupés | 1 699 914 138 | 74,98 |
| Avec le rendu logiciel optimisé | 1 366 804 323 | 60,29 |

Le gain vidéo observé entre les deux dernières variantes est de 14,69
instructions hôte par pas. Il ne mesure pas le coût vidéo restant.
Les [anciens chronométrages](GBA-VIDEO.fr.md) utilisent le CPU interprété.
**Première tâche** — ventiler les 60,29 instructions du binaire actuel
avant de fixer le budget de préparation Vulkan. Conserver les mêmes
entrées, options de compilation, nombres de pas et empreintes.

## 1. Isoler le coût et alléger le chemin logiciel

- [x] Dans m0boy, instrumenter séparément les fonds texte et affines,
  les sprites, la composition de `targets/gba/runtime/gba_ppu.c`, la
  conversion de `gba_play.c` et les empreintes de `gba_boot.c`. Comparer
  une version instrumentée et une version normale. Utiliser
  `perf stat -e instructions:u` sur la seconde et attribuer les coûts
  avec un profil par symbole. Mesurer aussi la durée par trame.
  M2 a mesuré les fonds, les objets, la composition et les empreintes ;
  [V29](JOURNAL.fr.md#v29) complète la conversion (4,008 µs), la
  présentation (0,952 µs), la durée (2 680,092 µs) et le surcoût des
  sondes (+0,026 %).
- [x] [V1 sur patch](JOURNAL.fr.md#v1) — Extraire l'avancement des origines affines de `gba_draw_line`.
  L'exécuter exactement une fois par ligne visible, même en blanc forcé.
  Garder `gba_line_start`, fenêtres, mosaïque, DMA, timers et IRQ sur le CPU.
  Ajouter un mode de mesure sans production de pixels pour les parcours
  qui ne les consomment pas. Vérifier CPU, mémoire, audio et dates des IRQ.
  Ce mode ne valide aucune image.
- [x] Mesurer le bénéfice de listes de sprites actifs par ligne, invalidées
  sur changement d'OAM. Préserver l'ordre des 128 entrées et les objets
  hors écran qui consomment le budget. Tester séparément la réutilisation
  des rangées de tuiles décodées par version VRAM et la composition SIMD
  des lignes opaques. Garder les indices de palette jusqu'à la composition.
  Rejeter chaque variante qui augmente le coût total sur le corpus.
  Mesure et décision : [V30](JOURNAL.fr.md#v30) — listes actives −0,048 %,
  cache de tuiles +27,13 % rejeté, SIMD SSE2 −0,951 % sous option.

## 2. Capturer les entrées sans ralentir chaque instruction ARM

[V2 validée sur patch](JOURNAL.fr.md#v2) sur m0boy `4c71848e`.

- [x] Dans `gba_bus.c`, au point actuel de `LCD_HBLANK`, figer l'état de
  la ligne visible avant l'incrément affine et avant `LCD_HBLANK_DMA`
  et `LCD_HBLANK_IRQ`. Conserver l'ordre existant de `LCD_VIDEO`.
  À l'entrée en VBlank, ligne 160, fermer la trame avant le DMA VBlank.
  Gérer chaque trame même si un long DMA en traverse plusieurs.
- [x] Définir un enregistrement par ligne avec mode, page, priorités,
  défilements, origines et matrices affines, fenêtres actives, mosaïque,
  mélange, luminosité, blanc forcé et échange du vert. Versionner VRAM,
  OAM et palette. Partir d'une copie initiale puis conserver les versions
  des seuls blocs modifiés dont les lignes ont besoin. Comparer des blocs
  de 256 octets et 1 Kio. Journaliser les octets et versions par trame.
- [x] Marquer les blocs après les écritures effectives du bus, y compris
  DMA, BIOS HLE, chemins AOT directs, miroirs et écritures partielles.
  Auditer les écritures de deepeel hors bus. Ne jamais sonder le matériel
  à chaque instruction ou bloc. Tester une palette changée à chaque HBlank
  et deux écritures dans le même bloc entre deux captures.
- [x] Rejouer ces enregistrements sur CPU et comparer chaque ligne au
  chemin logiciel direct avant de développer les shaders. En cas de
  saturation, conserver toutes les versions par extension ou lot partiel.
  Aucune perte silencieuse de ligne.

## 3. Construire le moteur Vulkan à résolution native

- [x] Créer dans m0boy un module vidéo GBA optionnel et un exécutable de
  test hors écran. Examiner la création du périphérique et la présentation
  de `targets/saturn/video` pour séparer les parties communes. Précompiler
  les shaders en SPIR-V, intégrer leur génération et leur inclusion aux
  projets PC exportés par m0recomp. Tester aussi la construction sans Vulkan.
  Démontré par V3 à V5 et le test `gba_vulkan_test` du dépôt amont.
- [x] Allouer une file circulaire de ressources par trame en vol. Transférer
  les états de ligne et les blocs référencés dans des tampons persistants.
  Viser une soumission de calcul par trame, avec dépendances explicites
  transfert → calcul → présentation. Attendre la fin d'utilisation avant
  de recycler un tampon. Éviter les attentes CPU par ligne et toute relecture
  GPU en lecture normale. Jalon : [V31](JOURNAL.fr.md#v31) — deux
  emplacements, soumissions ordonnées par sémaphore, test `gba_ring`.
- [x] Premier test vertical en mode 3. Un shader de calcul lit la VRAM
  versionnée, applique les coordonnées affines et écrit les couleurs
  BGR555 dans un tampon entier. Comparer les 38 400 valeurs avant toute
  conversion pour l’écran. Voir [V3](JOURNAL.fr.md#v3).
- [x] Ajouter les modes 4 et 5, pages, transparence
  et limites, puis les fonds texte et affines des modes 0 à 2.
- [x] Construire sur GPU les listes ordonnées d'objets par ligne. Reproduire
  le budget de cycles, les objets affines doubles, la priorité transmise
  par un pixel transparent, les égalités, la fenêtre objet et les objets
  semi-transparents. Comparer les listes avec le CPU avant composition.
- [x] Composer les deux couches visibles par pixel en calcul entier avec
  les mêmes arrondis que le PPU. Tester fenêtres, mosaïque, arrière-plan,
  coefficients saturés et blanc forcé. Traiter l'échange du vert par paire
  de pixels pour éviter deux écritures concurrentes. Voir [V4](JOURNAL.fr.md#v4).
- [x] Convertir en couleur
  d'affichage uniquement dans la passe de présentation.

## 4. Brancher, vérifier et décider du défaut

- [x] Prévoir les choix logiciel, Vulkan et comparaison dans le lecteur
  PC, puis dans deepeel. En mode Vulkan seul, vérifier par compteur que
  le compositeur logiciel n'est jamais appelé. Rendre explicite toute
  indisponibilité du GPU. Conserver le logiciel pour les tests sans GPU.
  Le lecteur PC est démontré par V5 ; [V32](JOURNAL.fr.md#v32) ajoute
  `--video soft|vulkan|compare` dans deepeel, le compteur de lignes
  logicielles et le repli explicite (`BUILD_GBA_VULKAN`).
- [x] Dans `src/mach/gba_machine.c`, isoler les ressources du pilote des
  instantanés et des clés de couverture. À la restauration ou au changement
  de fork, invalider les versions dérivées et écarter les images en vol
  de l'ancien chemin. Pour une reprise en milieu de trame, ne présenter
  que la première trame complète du nouveau chemin, ou restaurer son
  préfixe si une empreinte complète est exigée. Jalon :
  [V33](JOURNAL.fr.md#v33).
- [x] Générer les cas synthétiques dans le répertoire de construction.
  Couvrir les modes 0 à 5, changements de page, écritures HBlank, DMA,
  fenêtres croisées, mélange, limites de sprites et reprise de fork.
  Sur différence, enregistrer trame, ligne, x, couches, couleurs attendue
  et obtenue, registres et versions mémoire. Exiger zéro pixel différent à
  1× et les mêmes pas, registres, IRQ, DMA, audio et replis. Jalon :
  [V34](JOURNAL.fr.md#v34) — fixture `fix_gba_video.gba` et test
  `gba_video_choice` ; les tests m0boy couvrent les modes et effets.
- [x] [Mesures V5](JOURNAL.fr.md#v5). Rejouer les 300 trames de référence puis des scènes animées chargées
  des trois cartouches du [profil initial](GBA-VIDEO.fr.md), hors dépôt.
  Publier CPU seul, Vulkan hors écran et Vulkan présenté, à entrées égales,
  sur au moins trois passages après chauffe. Relever instructions CPU par
  pas, préparation et attente CPU, octets transférés, temps GPU, durée
  médiane et 95e centile de la trame, GPU et pilote. Séparer lecture de
  contrôle et présentation. Un compteur CPU seul ne mesure pas le GPU.
- [x] Proposer Vulkan par défaut sur les configurations validées si le coût
  hôte baisse et si le 95e centile de bout en bout ne régresse pas face au
  logiciel présenté à la même résolution. Sinon garder le choix explicite
  et identifier le coût dominant. Décision en [V35](JOURNAL.fr.md#v35) :
  garder SDL par défaut et Vulkan explicite ; le coût dominant reste la
  composition GPU et l’attente de présentation sur les trames lentes.
- [x] [V6](JOURNAL.fr.md#v6) — Mode 3 BG2 seul à 480 × 320 hors écran.
  Les 153 600 couleurs concordent. Avec relecture, la médiane vaut 2,95 fois
  celle à 1×. Le shader expérimental reste réservé aux tests.
- [x] [V7](JOURNAL.fr.md#v7) — Chronométrer les deux soumissions hors écran.
  À 2×, le GPU compose en 2,18 ms en médiane.
- [x] [V8](JOURNAL.fr.md#v8) — Décomposer la relecture côté hôte.
  Le memcpy domine aux deux résolutions.
- [x] [V9](JOURNAL.fr.md#v9) — Comparer les types mémoire de relecture.
  Sur RADV REMBRANDT à 2×, le type 5 avec cache réduit la médiane de 82 %.
- [x] [V10](JOURNAL.fr.md#v10) — Réutiliser le tampon après synchronisation.
  La relecture accélère aux deux résolutions.
- [x] [V11](JOURNAL.fr.md#v11) — À 1×, hausse du p95 dans 3 paires sur 10.
- [x] [V12](JOURNAL.fr.md#v12) — Sur les cinq trames les plus lentes,
  la hausse du temps GPU médian dépasse celle du résidu dans 19 séries sur 20.
- [x] [V13](JOURNAL.fr.md#v13) — Le GPU contribue le plus aux trois hausses
  au rang 95.
- [x] [V14](JOURNAL.fr.md#v14) — Aux rangs 93 à 97, le GPU domine 15 des
  17 hausses.
- [x] [V15](JOURNAL.fr.md#v15) — La hausse se concentre après la marque
  précédant le premier dispatch.
- [x] [V16](JOURNAL.fr.md#v16) — Avec 160, 20 puis 1 dispatch, la médiane
  après la marque passe de 2 343 à 351 puis 43 µs.
- [x] [V17](JOURNAL.fr.md#v17) — À VRAM fixe, les trois découpages donnent
  entre 15,75 et 17,36 µs après la marque. Les mesures V18 apparient les trames.
- [x] [V18](JOURNAL.fr.md#v18) — À 160 dispatchs, les copies et barrières
  intermédiaires ajoutent ensemble 770,02 µs après la marque.
- [x] [V19](JOURNAL.fr.md#v19) — À VRAM fixe, les barrières seules ajoutent
  522,83 µs à 160 dispatchs.
- [x] [V20](JOURNAL.fr.md#v20) — À barrières égales, les mises à jour VRAM
  ajoutent 256,82 µs à 160 dispatchs.
- [x] [V21](JOURNAL.fr.md#v21) — À copies identiques, aucun surcoût stable
  lié aux valeurs.
- [x] [V22](JOURNAL.fr.md#v22) — Le filtre évite les copies redondantes mais
  alourdit la capture.
- [x] [V23](JOURNAL.fr.md#v23) — Référencer les blocs capturés réduit le temps
  médian de capture face à V22.
- [x] [V24](JOURNAL.fr.md#v24) — Face au parcours sans filtre, le gain cumulé
  est stable en signe à valeur constante.
- [x] [V25](JOURNAL.fr.md#v25) — À 50 % de redondance, les copies sont
  divisées par deux et le cumul baisse dans les deux ordres.
- [x] [V26](JOURNAL.fr.md#v26) — À 25 % et 10 %, le cumul baisse encore
  dans les deux ordres.
- [x] [V27](JOURNAL.fr.md#v27) — Même avec une seule écriture redondante
  par trame, le cumul baisse dans les deux ordres aux périodes 1 et 8.
  Sans redondance, la capture alourdit le cumul.
- [x] [V28](JOURNAL.fr.md#v28) — Sur les scènes réelles du profil V5, le
  filtre persistant ne retire aucune copie, barrière ou dispatch ; il reste
  expérimental et n’est pas activé en lecture.
- [x] [V29](JOURNAL.fr.md#v29) — Conversion et présentation sous 0,2 % de la
  trame logicielle ; surcoût des sondes 0,026 %. M2 complété.
- [x] [V30](JOURNAL.fr.md#v30) — Listes actives −0,048 %, cache de tuiles
  +27,13 % rejeté, SIMD SSE2 −0,951 % sous option ; défaut inchangé.
- [x] [V31](JOURNAL.fr.md#v31) — File circulaire de deux trames en vol dans
  le backend Vulkan commun ; test `gba_ring`, export identique à M1.
- [x] [V32](JOURNAL.fr.md#v32) — Choix logiciel/Vulkan/comparaison et
  compteur dans deepeel ; repli GPU explicite.
- [x] [V33](JOURNAL.fr.md#v33) — Isolation des ressources vidéo de
  `gba_machine.c` aux instantanés et aux fourches.
- [x] [V34](JOURNAL.fr.md#v34) — Corpus synthétique généré à la construction
  et diagnostics de divergence complets.
- [x] [V35](JOURNAL.fr.md#v35) — Décision du défaut vidéo : SDL explicite,
  coût dominant la composition GPU et l’attente de présentation.

## Réduction restante hors vidéo

Même un rendu gratuit laisserait les accès mémoire et les échéances CPU.
Mesurer à nouveau après chaque changement, en séparant le code recompilé
du temps des périphériques.

1. **GBA** — profiler les appels résiduels à `gba_begin_thumb`,
   `gba_memory` et `gba_access`. Classer les réservations refusées par
   cause (FIFO, échéance, IRQ, changement de banque). Étendre les séquences
   aux accès RAM prouvés sûrs et grouper les transferts multiples sans
   franchir une échéance ni masquer une écriture de code.
2. **GP32** — à partir des 35,29 instructions x86 par pas mesurées,
   reprofiler `memory`, `translate` et `armv4t_block`. Mutualiser les
   contrôles des transferts contigus tant que permissions, ligne de cache
   et observateurs le permettent. Tester les fautes en milieu de transfert
   et l'ordre du tampon d'écriture.
3. **ARM commun** — classer les boucles restantes par coût dynamique.
   Pour chaque remplacement HLE, prouver les entrées, sorties, drapeaux et
   effets mémoire, borner le saut au prochain événement et comparer le
   chemin précis. Mesurer séparément la taille du code et les instructions
   hôte. Zéro repli ne suffit pas à démontrer la vitesse d'un port natif.
