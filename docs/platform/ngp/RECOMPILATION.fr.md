# Neo Geo Pocket : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : tout le modèle : régions, budget (P6).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : moyenne, après les régions ; Z80 sonore sur son fil.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| NEOGEO Pocket (TLCS-900) | non isolé | non isolé | 2983 | `ngp_tick` et handlers d'interpréteur (P6) |

## Constats

Les numéros renvoient aux deux audits d'origine.

### P6. NEOGEO Pocket : le temps est avancé à chaque instruction (confirme N1)

- Où : `targets/ngp/runtime/ngp.c:669` à `:694` et `:313` (`ngp_tick`), `recompiler/src/system/ngp/emitter.cpp:479`.
- Mesuré : boucle de calcul, `ngp_tick` = 21 % et `ngp_check_pending` = 5 % du total natif, soit environ 85 instructions
  hôte par instruction (27 à 30 dans l'hôte interprété, compilé autrement). Les handlers `src_ops`/`reg_ops` restent
  appelés : la traduction n'économise que le décodage (natif 2983 M, interpréteur 3356 M, hôtes différents).
- Faire : échéance unique (ligne, timers, Z80, IRQ), puis régions avec handlers spécialisés.
- Gain estimé : 30 à 60 % du cœur et du tick. Risque : moyen. Effort : P (tick), G (régions).
- Vérifier : `run_hash` natif contre `ngp_host` (identiques aujourd'hui sur ce banc), `tests/test_ngp_e2e.py`.

### N1. NGP : une fonction C par instruction

- Où : `recompiler/src/system/ngp/emitter.cpp:479` (`r_N` par instruction) et `:526` (table de hachage),
  `targets/ngp/runtime/ngp_cpu.c:1615` (entrée par `ngp_step`), `targets/ngp/runtime/ngp.c:669` à `:694`
  (`ngp_tick` puis test de boucle après chaque instruction), `:313` (`ngp_tick` : ligne, timers, PSG, Z80, IRQ).
- Coût : non mesuré. Par instruction : recherche, appel indirect, handler de l'interpréteur, puis tout `ngp_tick`. Le
  traducteur n'économise que le décodage.
- Faire : d'abord `ngp_tick` à échéance (rien avant le prochain évènement de ligne, timer ou Z80), qui sert aussi à
  l'interpréteur. Puis des régions comme en NES, handlers spécialisés pour les opérations les plus exécutées.
- Gain estimé : 30 à 60 % des instructions du cœur et du tick.
- Risque : moyen (points d'acceptation des IRQ). Effort : P pour le tick, G pour les régions.
- Vérifier : `run_hash` contre l'interpréteur, `tests/ngp_fixture.py`, rejeux.
