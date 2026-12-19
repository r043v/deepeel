# Recompilation SH-2 par blocs (Saturn) — conception

Objectif : sortir du coût de `step_body` (décodage, interlock, attente de fetch, tick par instruction ; `step_inner` ≈ 47 % du profil NiGHTS, aucune boucle
interne isolable) en décodant **une fois par bloc** et en exécutant les blocs sans repasser par le chemin général. Contrainte absolue : **mêmes cycles, mêmes
accès bus, même ordre vis-à-vis de l'esclave** que l'interpréteur actuel (référence Saturnus), donc une capture DSY4 identique octet pour octet sur 1500 trames.

## Ce que le pas général fait aujourd'hui (`sh2.c`, `step_body`)

1. NMI / IRQ / erreur d'adresse / HLE BIOS (`bios_hle`), puis `fetch` + attente de fetch du bus (`bus_fetch_wait`), `op_flags[op]`.
2. Pipeline multiplieur (`MA_until`/`MM_until`), `load_interlock`, décodage (`saturn_decode`), `sequential()` ou branche (+ créneau de délai exécuté dans le même pas).
3. Cycles = base + extras, `extra_cycles`, puis `owed`/`deadline` (lot) ou `saturn_devices_tick`, et `slave_catch_up` après chaque pas du maître.
4. Déjà en place : `chain()` (code en WRAM, pas de ré-évaluation des IRQ tant que le lot n'est pas vidé) et `idle()` (boucles d'attente).

## Étapes

- **B0 (cette étape)** : table de blocs par adresse physique (clé = adresse, invalidée par écriture dans la page, purge de cache CCR, changement de code en WRAM) ; un
  bloc = suite d'instructions jusqu'à la première branche incluse (avec son créneau) ou la première instruction « à effet de bord » (accès hors WRAM/ROM
  mise en cache, TAS, SLEEP, TRAPA, RTE, écriture de registre sur puce). Les opcodes d'un bloc sont prédécodés (champ, handler, cycles de base, `op_flags`).
- **B1** : exécution du bloc dans une boucle serrée qui garde `pc`/`owed` en locaux et n'appelle `slave_catch_up` que lorsque l'horloge du maître dépasse
  l'horloge de l'esclave (l'ordre bus dépend de ce rattrapage : il doit rester entre deux accès bus, pas entre deux ALU pures — à prouver par DSY4 identique).
- **B2** : instructions ALU pures fusionnées (suites sans accès mémoire : somme des cycles précalculée, interlock résolu à la compilation du bloc).
- **B3** : échappement vers `step_body` pour tout ce qui n'est pas prouvé identique (interruption possible, `deadline` atteinte, observation, `alternate`).
- **B4** (but final deepeel) : le même découpage en blocs sert de base à la recompilation statique : blocs émis en C depuis la couverture (`rtcode`), avec repli
  interpréteur marqué pour le code non couvert.

## Validation

Chaque étape : capture DSY4 des 1500 premières trames de NiGHTS identique (hash du flux d'événements et des domaines), puis watch 8700 trames contre Saturnus,
puis bench avant/après (0,3× aujourd'hui, cible > 0,6×). Commutateur d'urgence : `DEEPEEL_SAT_NOBLOCKS=1`.

État : conception écrite ; B0 non commencée (le watch jusqu'au boss tourne, pas de reconstruction pendant ce temps).
