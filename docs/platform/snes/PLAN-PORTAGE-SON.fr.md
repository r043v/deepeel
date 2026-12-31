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

**Prochaine action vérifiable.** Réduire ^02(99|9a) avec snes_sound_reduce.py
sur 200 trames (diagnostic « earliest write mismatch: frame 63, port 5C »).
Les pages passent séparément. Vérifier ensuite la couverture complète ($5C à 59)
avant de fusionner le transfert en appel pilote.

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
