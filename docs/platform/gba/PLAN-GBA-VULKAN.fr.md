# GBA — optimiser le rendu et le porter sur Vulkan

**Reprise du 27 décembre** — voir le [plan GBA](PLAN.fr.md). La révision
m0boy `ded449c5` contient déjà la capture, le shader et l’intégration PC.
Consulter son `docs/platform/gba/VULKAN.fr.md` avant de reprendre les cases
historiques ci-dessous.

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

- [ ] Dans m0boy, instrumenter séparément les fonds texte et affines,
  les sprites, la composition de `targets/gba/runtime/gba_ppu.c`, la
  conversion de `gba_play.c` et les empreintes de `gba_boot.c`. Comparer
  une version instrumentée et une version normale. Utiliser
  `perf stat -e instructions:u` sur la seconde et attribuer les coûts
  avec un profil par symbole. Mesurer aussi la durée par trame.
- [ ] Extraire l'avancement des origines affines de `gba_draw_line`.
  L'exécuter exactement une fois par ligne visible, même en blanc forcé.
  Garder `gba_line_start`, fenêtres, mosaïque, DMA, timers et IRQ sur le CPU.
  Ajouter un mode de mesure sans production de pixels pour les parcours
  qui ne les consomment pas. Vérifier CPU, mémoire, audio et dates des IRQ.
  Ce mode ne valide aucune image.
- [ ] Mesurer le bénéfice de listes de sprites actifs par ligne, invalidées
  sur changement d'OAM. Préserver l'ordre des 128 entrées et les objets
  hors écran qui consomment le budget. Tester séparément la réutilisation
  des rangées de tuiles décodées par version VRAM et la composition SIMD
  des lignes opaques. Garder les indices de palette jusqu'à la composition.
  Rejeter chaque variante qui augmente le coût total sur le corpus.

## 2. Capturer les entrées sans ralentir chaque instruction ARM

- [ ] Dans `gba_bus.c`, au point actuel de `LCD_HBLANK`, figer l'état de
  la ligne visible avant l'incrément affine et avant `LCD_HBLANK_DMA`
  et `LCD_HBLANK_IRQ`. Conserver l'ordre existant de `LCD_VIDEO`.
  À l'entrée en VBlank, ligne 160, fermer la trame avant le DMA VBlank.
  Gérer chaque trame même si un long DMA en traverse plusieurs.
- [ ] Définir un enregistrement par ligne avec mode, page, priorités,
  défilements, origines et matrices affines, fenêtres actives, mosaïque,
  mélange, luminosité, blanc forcé et échange du vert. Versionner VRAM,
  OAM et palette. Partir d'une copie initiale puis conserver les versions
  des seuls blocs modifiés dont les lignes ont besoin. Comparer des blocs
  de 256 octets et 1 Kio. Journaliser les octets et versions par trame.
- [ ] Marquer les blocs après les écritures effectives du bus, y compris
  DMA, BIOS HLE, chemins AOT directs, miroirs et écritures partielles.
  Auditer les écritures de deepeel hors bus. Ne jamais sonder le matériel
  à chaque instruction ou bloc. Tester une palette changée à chaque HBlank
  et deux écritures dans le même bloc entre deux captures.
- [ ] Rejouer ces enregistrements sur CPU et comparer chaque ligne au
  chemin logiciel direct avant de développer les shaders. En cas de
  saturation, conserver toutes les versions par extension ou lot partiel.
  Aucune perte silencieuse de ligne.

## 3. Construire le moteur Vulkan à résolution native

- [ ] Créer dans m0boy un module vidéo GBA optionnel et un exécutable de
  test hors écran. Examiner la création du périphérique et la présentation
  de `targets/saturn/video` pour séparer les parties communes. Précompiler
  les shaders en SPIR-V, intégrer leur génération et leur inclusion aux
  projets PC exportés par m0recomp. Tester aussi la construction sans Vulkan.
- [ ] Allouer une file circulaire de ressources par trame en vol. Transférer
  les états de ligne et les blocs référencés dans des tampons persistants.
  Viser une soumission de calcul par trame, avec dépendances explicites
  transfert → calcul → présentation. Attendre la fin d'utilisation avant
  de recycler un tampon. Éviter les attentes CPU par ligne et toute relecture
  GPU en lecture normale.
- [ ] Premier test vertical en mode 3. Un shader de calcul lit la VRAM
  versionnée, applique les coordonnées affines et écrit les couleurs
  BGR555 dans un tampon entier. Comparer les 38 400 valeurs avant toute
  conversion pour l'écran. Ajouter les modes 4 et 5, pages, transparence
  et limites, puis les fonds texte et affines des modes 0 à 2.
- [ ] Construire sur GPU les listes ordonnées d'objets par ligne. Reproduire
  le budget de cycles, les objets affines doubles, la priorité transmise
  par un pixel transparent, les égalités, la fenêtre objet et les objets
  semi-transparents. Comparer les listes avec le CPU avant composition.
- [ ] Composer les deux couches visibles par pixel en calcul entier avec
  les mêmes arrondis que le PPU. Tester fenêtres, mosaïque, arrière-plan,
  coefficients saturés et blanc forcé. Traiter l'échange du vert par paire
  de pixels pour éviter deux écritures concurrentes. Convertir en couleur
  d'affichage uniquement dans la passe de présentation.

## 4. Brancher, vérifier et décider du défaut

- [ ] Prévoir les choix logiciel, Vulkan et comparaison dans le lecteur
  PC, puis dans deepeel. En mode Vulkan seul, vérifier par compteur que
  le compositeur logiciel n'est jamais appelé. Rendre explicite toute
  indisponibilité du GPU. Conserver le logiciel pour les tests sans GPU.
- [ ] Dans `src/mach/gba_machine.c`, isoler les ressources du pilote des
  instantanés et des clés de couverture. À la restauration ou au changement
  de fork, invalider les versions dérivées et écarter les images en vol
  de l'ancien chemin. Pour une reprise en milieu de trame, ne présenter
  que la première trame complète du nouveau chemin, ou restaurer son
  préfixe si une empreinte complète est exigée.
- [ ] Générer les cas synthétiques dans le répertoire de construction.
  Couvrir les modes 0 à 5, changements de page, écritures HBlank, DMA,
  fenêtres croisées, mélange, limites de sprites et reprise de fork.
  Sur différence, enregistrer trame, ligne, x, couches, couleurs attendue
  et obtenue, registres et versions mémoire. Exiger zéro pixel différent à
  1× et les mêmes pas, registres, IRQ, DMA, audio et replis.
- [ ] Rejouer les 300 trames de référence puis des scènes animées chargées
  des trois cartouches du [profil initial](GBA-VIDEO.fr.md), hors dépôt.
  Publier CPU seul, Vulkan hors écran et Vulkan présenté, à entrées égales,
  sur au moins trois passages après chauffe. Relever instructions CPU par
  pas, préparation et attente CPU, octets transférés, temps GPU, durée
  médiane et 95e centile de la trame, GPU et pilote. Séparer lecture de
  contrôle et présentation. Un compteur CPU seul ne mesure pas le GPU.
- [ ] Proposer Vulkan par défaut sur les configurations validées si le coût
  hôte baisse et si le 95e centile de bout en bout ne régresse pas face au
  logiciel présenté à la même résolution. Sinon garder le choix explicite
  et identifier le coût dominant. Réserver la HD affine à une étape
  ultérieure, indépendante du verdict exact à 1×.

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
