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

**Prochaine action vérifiable.** Reconstruire m0recomp avec m0boy 00670bc9. Sur Actraiser, mesurer
avec `--coverage` et `--spx` les envois et acquittements du 65816, puis remplacer une séquence reconnue
par un appel direct au pilote. Compter les séquences et accès évités, contrôler le repli si le protocole
ne correspond pas et comparer 1 800 trames avec `deepeel desync audible`.

### État et ordre de travail

- Étapes 0–5 en place. Export `--spx` à la première exécution (deepeel 4285bc55), traduction C gardée,
  synchronisation sans coût artificiel +36, DSP par blocs, attentes IPL accélérées. Consommer en avance a
  déjà décalé le son. Préserver la chronologie audible lors du remplacement du dialogue.
- Étape 6 ouverte. `snes_sound_command` observe les envois. `SMP_SND_DP` compte les lectures et lit encore
  le bus. Le compteur « api reads » ne prouve aucun shunt. m0boy 5a99d443 corrige la lecture de l’opérande,
  compacte les régions de NOP et corrige la décimale du pourcentage.
- Terranigma conforme après traduction des 16 TCALL (00670bc9). Restent les replis IPL, chargement et code réécrit.
  Remesurer avec `--coverage` côté CPU avant de remplacer les séquences 65816. Reconnaître les trois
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
Seul Terranigma a été remesuré après TCALL. Voir les deux dernières entrées son du journal.
