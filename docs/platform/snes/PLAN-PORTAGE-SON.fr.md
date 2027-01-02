# Plan : portage natif du son SNES (SPC700 et DSP)

Contexte permanent de ce chantier. Le relire au début de chaque session, l'actualiser à la fin (état, mesures,
prochaine action vérifiable). Modèle général : [RECOMPILATION-PORTAGE.fr.md](../../RECOMPILATION-PORTAGE.fr.md).

## Règles de travail

- Travailler dans les dépôts `deepeel` (`memscan`, branche `master`) et `m0boy` (branche `main`), **à jour**
  (`git pull --rebase` avant chaque étape et avant chaque push). Pas de branche ni de copie gardée à part.
- Une étape par session : implémenter, test ciblé, commit, push, mise à jour de ce plan et de `JOURNAL.fr.md`, puis pause.
  La suite de tests complète se passe à la fin du plan.
- Signature : `Co-Authored-By: nom de l’agent et adresse correspondante` ; auteur git inchangé.
- Aucune ROM, aucun son, aucune mémoire du processeur son ni code traduit d'un jeu dans les dépôts.
- Aucun code repris d'un autre émulateur.
- Toute divergence se traque avec `deepeel desync` ; un reverse fait à la main doit ensuite l'enrichir, sans cas propre
  à un jeu.
- L'analyse (ce qui est exécuté, chargé, écrit) va dans deepeel ; la traduction et l'exécution vont dans m0boy.
- Essais sans son réel (`SDL_AUDIODRIVER=dummy`), gros fichiers sur `/run/media/m/Windows`, au plus 2 compilations
  en parallèle.
- Ne pas toucher au 68000 (autre agent).

## Reprise au 31 décembre 2026 — Actraiser et appels directs

**But PC.** Son entièrement natif. Shunter le maximum de code 65816 traduit grâce à des appels directs
à l’API du pilote, acquittements compris. En portage, juger le son à l’oreille et avec `desync audible`.
Le fidèle reste l’oracle. Aucun traitement propre à une ROM.

**Prochaine action vérifiable (2 janvier 2027).** Aucune sur le SPC700 : part interprétée à 0,2 % sur les trois jeux
([relevés](#relevés-du-1er-janvier-2027)). La réduction de `^02(99|9a)` (premier écart `$5C` trame 59) est en pause : les
écritures directes vers les ports n’ont montré aucun gain. La commande de haut niveau (point 3) demande de réécrire un
moteur musical par jeu, ce que la règle « aucun traitement propre à une ROM » n’autorise pas sans décision du
propriétaire. Ouvert : l’IPL `$FFC0+` et la [sensibilité au temps CPU](#sensibilité-du-portage-au-temps-cpu).

**Jalon m0boy e54f240c.** STA absolus directs sur les quatre ports, préparation
des arguments recalée. Les 11 PC et ^029a passent. Sur 1 800 trames, 547 202
accès évités, direct et bus identiques. Aucun gain mesuré (+3,7 % de temps CPU
utilisateur en direct). Écart au fidèle inchangé. Voir le journal.

**Réduction CPU.** `tools/snes_sound_reduce.py` resserre la sélection autour
d’un diagnostic de `desync audible`. Avant e54f240c, les 11 PC suffisaient à reproduire le retard
sans aucun accès direct. Enlever une borne le masquait.

**Jalon m0boy 180f15d0.** Parcours de blocs 16 bits recalé. Page $02:99
conforme seule sur 200 trames. En couverture complète, direct et bus identiques,
mais 20 écritures DSP de moins que bbe4e846 et premier écart au fidèle inchangé
($5C trame 59). PCM dans les tolérances face au jalon précédent uniquement.

**Jalon m0boy bbe4e846.** STA 16 bits vers $2140 accessible après changement de
largeur. Actraiser, 87 556 octets envoyés directement, 543 761 accès évités.
Direct et bus identiques. Le PCM change dans les tolérances par rapport à 04756531.
L’écart au fidèle persiste ($5C trame 59, $00 à 126 contre 147).

**Jalon m0boy 04756531.** Attente directe CMP 16 bits, deux lectures ordonnées.
417 408 accès évités, 1,496 s contre 1,508 s via le bus sur Actraiser (médianes,
écart de 0,8 % dans la variabilité). Même hash audio, même divergence du fidèle.
Le transfert complet et la commande de haut niveau restent à traduire.

**Jalon m0boy 9fd84254.** Copie indexée vers WRAM recalée. Page $02:C3 conforme sur
200 trames. En couverture complète, premier écart $5C à 59 au lieu de 56, $00 à 126
contre 147. Direct et bus identiques, PCM encore divergent du fidèle.

**Jalon m0boy 820317e4.** L’attente d’écho 8 bits directe conserve la cadence CPU, y compris
en fin de région. Actraiser, $02:9A62 seul conforme sur 200 trames. En couverture complète,
$0C trame 19, premier écart hors tolérance déplacé de 23 à 56, mais avance ultérieure accrue
de 19 à 23 trames. Direct et bus identiques sur 1 800 trames. PCM encore divergent du fidèle.

**Jalon m0boy 3703fec9.** Les boucles STZ $0000,X 16 bits, INX, INX, BNE en WRAM
gardent leurs cycles et rendent la main aux événements. Sur Actraiser, chacune et les deux
ensemble donnent $0C trame 19 et 11 959 écritures synchrones sur 200 trames. En couverture
complète $0C passe de 7 à 20, PCM toujours divergent sur 1 800 trames. Voir le journal.

**Jalon m0boy 5adb72b8.** m0recomp reconstruit. Envoi et attente d’écho 8 bits par boîte aux lettres
directe, 89 678 accès au bus évités sur Actraiser. Résultat identique au portage CPU précédent et au
repli forcé. Le pilote lit encore les octets via les latches SPC. Les commandes de haut niveau restent
à traduire. Voir le journal pour reproduire et distinguer les deux références.

### État et ordre de travail

- Étapes 0–5 en place. Export `--spx` à la première exécution (deepeel 4285bc55), traduction C gardée,
  synchronisation sans coût artificiel +36, DSP par blocs, attentes IPL accélérées. Consommer en avance a
  déjà décalé le son. Préserver la chronologie audible lors du remplacement du dialogue.
- Étape 6 ouverte. `snes_sound_command` observe les envois. `SMP_SND_DP` compte les lectures et lit encore
  le bus. Le compteur « api reads » ne prouve aucun shunt. m0boy 5a99d443 corrige la lecture de l’opérande,
  compacte les régions de NOP et corrige la décimale du pourcentage.
- Terranigma conforme après traduction des 16 TCALL (00670bc9). Restent les replis IPL, chargement et code réécrit.
  Reconnaître les trois
  pilotes Quintet séparément par protocole, commencer par Actraiser. Conserver le dialogue pour les inconnus.
- Une avancée par session, mettre à jour ce plan et le [journal](JOURNAL.fr.md), commiter puis faire une pause.
  [Archive des expériences et critères](HISTORIQUE-PORTAGE-SON.fr.md).

### Mesure isolée du son, 1 800 trames sans rendu, sans couverture CPU

| Jeu | SPC interprété | Niveau max | Spectre min | desync audible |
|---|---:|---:|---:|---|
| Actraiser | 9,99 % | 0,044 | 0,9737 | conforme |
| Illusion of Time | 13,11 % | 0,044 | 0,9837 | conforme |
| Terranigma (F) | 11,30 % | 0,017 | 0,9994 | conforme |
| Dr. Mario (Japon NP) | 18,04 % | 0,032 | 0,9929 | conforme |
| Yoshi’s Island (USA) | 11,82 % | 0,030 | 0,9898 | conforme |

Parts recalculées sur les nombres de pas. Seuils de niveau 0,15 et de spectre 0,95.
Seul Terranigma a été remesuré après TCALL. Voir les mesures SPC du journal.

## Relevés du 1er janvier 2027

### Point 1 fait (1er janvier 2027)

600 trames, export `--spx` corrigé. Dr. Mario et Yoshi's Island non mesurés : cartouches absentes de la machine.

| jeu | interprété, 65816 non traduit (avant correction) | interprété, portage avec couverture |
|---|---|---|
| Actraiser | 5,6 % (13,8) | 10,4 % |
| Illusion of Time | 4,3 % (12,0) | 10,9 % |
| Terranigma | 13,3 % (95,9) | 18,8 %, puis 10,3 % (émetteur corrigé) |

Son sans couverture : identique à la référence sur les trois (niveau 0,000, spectre 1,0000, écritures à 0 trame).

Deux régressions trouvées et corrigées dans m0boy avec la couverture 65816 :

- `port_wait_loop` ne reconnaissait plus les attentes sur `$2140-$217F` et `$4210-$4212` (le portage ne finissait pas
  60 trames) ;
- les lectures de port spécialisées du pilote traduit (`MOV A/Y,$F4`, `CMP Y,$F4`) ne consommaient pas leur opérande :
  Illusion of Time s'arrêtait à la trame 44.

Point 2 (émetteur, 600 trames, empreintes inchangées par les deux derniers correctifs). L'export ne marque que des
débuts d'instruction et chaque plage vaut `[premier, dernier marqué + 3]` : l'émetteur décode donc toutes les adresses
marquées, chacune sous la garde de sa propre plage. Auparavant il s'arrêtait à la première instruction terminale d'une
plage, et la garde d'une voisine automodifiante rejetait des instructions saines.

| jeu | interprété avec couverture | sans couverture |
|---|---|---|
| Actraiser | 1,2 % | 3,3 % |
| Illusion of Time | 1,2 % | 3,7 % |
| Terranigma | 0,6 % | 0,4 % |

Reste : l'IPL `$FFC0+` et les instructions dont l'opérande est réécrit (boucle d'envoi `STA !abs+Y`).

**2 janvier 2027 — opérandes réécrits.** La garde ne couvre plus que ce que la traduction a figé : opcodes, cibles de
saut statiques, opérandes de port. Les autres opérandes sont lus en RAM à l'exécution. Part interprétée sur 1 800
trames : Actraiser 1,0 → 0,2 %, Illusion of Time 3,0 → 2,1 %, Terranigma 0,3 → 0,2 % ; empreintes identiques, et
`test_snes_spx_random.py` conforme sur les trois (300 trames). Reste : l'IPL `$FFC0+`. Sur Illusion of Time, les
adresses les plus interprétées (`$0DB0-$0DE1`, `$0D3F-$0D4C`) sont toutes absentes de
l'export : manque de couverture, pas de traduction. Avec un export pris
sur 2 946 trames au lieu de 587 (`deepeel snes explore ROM --spx F --max-total 100000000`), la part interprétée tombe
de 2,1 à 0,2 %, empreintes identiques. Les trois jeux sont à 0,2 % : la traduction du SPC700 n'est plus le frein.

Avec couverture, le portage joue le son plus tôt que le fidèle (attendu sans comptage de cycles) : le témoin du pilote
traduit est alors le même portage sans `--spx`.

### Profil après le point 2 (1er janvier 2027)

Instructions hôte, portage avec couverture, Release, 600 trames (`perf`, observations de l'outil) :

| composant | Actraiser | Illusion of Time | Terranigma |
|---|---|---|---|
| SPC700 (cœur d'exécution + code traduit) | 15,5 % | 18,6 % | 21,4 % |
| DSP | 7,3 % | 9,9 % | 9,2 % |
| vidéo | 37,3 % | 16,6 % | 24,3 % |
| 65816 traduit | 3,8 % | 4,4 % | 3,5 % |
| reste (interpréteur 65816, ordonnanceur) | 36,0 % | 50,4 % | 41,6 % |

La ligne SPC700 est le plafond de ce que le point 3 peut gagner ; le DSP reste dans les deux cas.

### Point 3 : non fait

Seul existe le shunt direct des écritures `$2140-$2143`, mesuré sans gain (journal du 31 décembre). Le remplacement
du dialogue par une API demande de réécrire les trois moteurs musicaux Quintet, un par jeu.

### Sensibilité du portage au temps CPU

Essai non retenu : payer le rafraîchissement DRAM d'avance, au début de chaque tranche, pour ne plus couper la
fenêtre native. Actraiser est identique (1 % d'instructions en moins). Illusion of Time et Terranigma restent sur un
écran noir : le 65816 écrit `$F0` sur `$2140` et attend un `$00` que le pilote ne répond jamais. Le portage, qui ne
vise pas un temps exact, ne devrait pas dépendre de ce point : cause à isoler.
