# Relecture du plan 6502 et dérivés — 28 décembre 2026

Avis sur les ajouts au [plan permanent](RECOMPILATION-6502.fr.md). **Retenir la priorité aux gains indépendants de la fusion et maintenir un moteur commun spécialisé à la génération.** La première décision mesurable concerne les appels SNES. La seconde concerne la validité du trajet de couverture NES.

## Ce que les mesures permettent de décider

Les valeurs de `tests/bench_reference.json` sont confirmées à moins de 2 % sur les constructions disponibles. Les colonnes donnent des instructions hôte par instruction invitée sur des boucles CPU synthétiques. Le mode appelé `native` dans ces bancs est le code recompilé fidèle. Aucune option de vrai portage n’est passée.

| Cible | Référence enregistrée | Fidèle local | Interprété local | Seuil indicatif si coût local divisé par deux |
|---|---:|---:|---:|---:|
| NES | 8,52 | 8,51 | 62,97 | 4,26 |
| PCE | 21,31 | 21,25 | 55,47 | 10,63 |
| SNES | 80,52 | 79,50 | 831,67 | 39,75 |

Ces seuils sont des objectifs à tester sur la même charge. Le coût PCE de 15 publié précédemment provenait d’une autre méthode. L’écart ne démontre aucune régression. La SNES appelle une sous-routine à chaque tour, ce qui favorise spécifiquement une optimisation des appels. Ajouter une boucle sans appel et un cas avec retours imprévisibles avant de généraliser. Aucun résultat de jeu, de coprocesseur ni de trame complète ne découle de ces chiffres.

### Reproduction et limites

Deepeel `514f5c3c`, m0boy local `6af54083`, sources de la relecture consultées par Git à `b54d0a91` (19 commits plus loin). La variante testée utilise le binaire du worktree `ds-perf2-1228` à `1b83452d` contenant `9114d430`. Révisions des arbres relevées indépendamment des binaires existants. GCC 16.2.1, Ryzen 7 PRO 6850H, x86-64-v3, LTO du banc, compteurs `perf`. Pour reproduire avec les deux compilateurs, définir `CANDIDAT` comme chemin du second m0recomp.

```bash
work=$(mktemp -d)
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy CMAKE_BUILD_PARALLEL_LEVEL=1
python3 tests/bench_platforms.py --deepeel build/deepeel --m0recomp build/bin/m0recomp --work "$work" nes pce snes
python3 tests/bench_platforms.py --deepeel build/deepeel --m0recomp "$CANDIDAT" --work "$work/branch" snes
diff -qr "$work/snes/proj/src" "$work/branch/snes/proj/src"
```

Le dernier contrôle montre uniquement `snes_gen.c` et `snes_gen.h` différents. La couverture et le programme de mesure sont identiques. Pour isoler chaque effet, copier le projet de base deux fois, remplacer dans une copie le C généré et dans l’autre l’en-tête, puis réutiliser la liste de fichiers et les options de `bench_snes`. Les appels directs JSR/JSL gardent un contrôle de marge, de profondeur et de reprise. L’en-tête remplace la division par six par une table avec repli.

### Décomposition du gain SNES

Sur 2 000 000 cycles demandés, les quatre variantes et l’interpréteur finissent à 2 000 001, PC $800E, empreinte `32659bf8`. Le dénominateur est 442 956 instructions. Temps du processus complet sur un cœur fixé, 12 passages par variante en ordre alterné, démarrage inclus.

| Variante | Hôte/invitée | Temps médian (ms) | Min–max (ms) |
|---|---:|---:|---:|
| Base | 79,50 | 3,647 | 3,595–3,831 |
| Appels seuls | 61,78 | 3,348 | 3,318–3,706 |
| Table seule | 77,50 | 3,606 | 3,531–3,758 |
| Ensemble | 59,41 | 3,359 | 3,319–3,543 |

Les appels seuls retirent 22,3 % des instructions hôte. Ensemble, les deux changements en retirent 25,3 % et réduisent la médiane de 7,9 %. Le bénéfice temporel supplémentaire de la table reste indémontré sur ces essais courts. Pour atteindre 39,75 depuis 59,41, il reste à éliminer environ 33 % du coût. Garder la référence antérieure pour le suivi du gain cumulé.

**Limite de fidélité à traiter avant toute extrapolation.** À 20 000 000 cycles demandés, les quatre variantes recompilées s’arrêtent à 20 000 011, PC $801C. L’interpréteur s’arrête à 20 000 000, PC $8010. Comparaison par `deepeel desync` sur des enregistrements DSY4 des trois champs du banc (cycles, PC, empreinte) aux deux échéances. Les trois champs divergent au second point. Lorsque l’interpréteur vise 20 000 011, les trois champs concordent. Cela établit un dépassement commun aux quatre variantes sur ce cas, sans en établir la cause ni garantir l’équivalence de tout l’état. Exclure ce second essai du calcul des gains. Ajouter un balayage des échéances autour de JSR/RTS avec contrôle précis du bus et des IRQ.

## Corrections proposées, par priorité

1. **Conserver deux points de comparaison.** Mesurer avant et après le changement SNES sur des révisions épinglées. Publier la branche avant le relevé initial ferait perdre la référence du gain. Garder la configuration optimisée du banc pour les décisions de performance. La consigne « sans LTO » contredit les options explicites de `tests/bench_platforms.py::bench_snes` et de `../m0boy/tests/6502_bench.py`. Réserver la compilation sans LTO au diagnostic ou publier une deuxième série distincte. Étendre les deux scripts pour N/2N/4N. Le premier délègue déjà NES et PCE au second.
2. **Tester l’alias UxROM aux deux extrémités.** L’import dans `recompiler/src/system/nes/generator.cpp::read_coverage` ignore les vues. En amont, `src/mach/nes_machine.c` ne configure ni `cov_windows` ni `cov_context`. Vérifier l’allocation de `win` dans `src/explore/core_workers.c` et l’émission dans `core_report.c`. L’hôte de m0boy écrit déjà les jetons dans `targets/nes/host/nes_host.c`. Tester séparément les deux producteurs, y compris deux PC pour le même offset, sans multiplier les coups. Normaliser la fenêtre fixe à $FF dans le traducteur. Le défaut de représentation est établi par lecture, son incidence à l’exécution reste à reproduire.
3. **Réduire le risque de fausse parité.** Ajouter un corpus externe adapté à chaque variante et des tests différentiels déterministes à graines enregistrées. Un corpus 6502 générique ne couvre ni les extensions HuC6280, ni tous les comportements du 2A03. Distinguer une source absente d’un succès. Tester les échéances IRQ autour de CLI/SEI/PLP en variant l’ancien et le nouveau I. Garder les autres cas matériels comme hypothèses jusqu’à validation. Pour toute divergence, utiliser `deepeel desync`. Le hachage du banc SNES ne retient que huit bits de A/X/Y/S, P, le PC et la WRAM. Ajouter K, D, DBR, E, registres complets, temps et événements au contrôle précis. Tester le son dans un scénario système séparé.
4. **Partager les passes, spécialiser la sémantique.** Le commentaire de `translator.h` explique pourquoi une troisième plateforme branchée directement sur le type actuel serait incorrecte. Un graphe paramétré par le type d’adresse, le contexte de sortie et les effets CPU permet de conserver un planificateur commun. Une régression reproductible doit bloquer l’extraction concernée. Mesurer aussi la taille et la fréquence de repli. Conserver les anciens émetteurs comme témoins pendant la transition.
5. **Prioriser les extensions d’après le profil.** À `b54d0a91`, le commit `eac3db7c` traduit déjà le code IPL chargé en RAM depuis le CD PCE et ajoute `pce_cd_end_to_end`. Tester le remplacement des octets sous le même MPR avant de conclure sur les versions dynamiques. Mesurer séparément RAM, opcodes non officiels et mappers. CNROM exige aussi la vérification des banques CHR. Profiler le SPC700 tôt sur une trame complète, puis décider du budget avec le DSP isolé. Le SA-1 réutilise le 65C816. SPC700 et Super FX relèvent de chantiers distincts.
6. **Clarifier les consignes.** La signature DeepSeek imposée est à retirer au profit du véritable intervenant selon `AGENTS.md`. Une exécution séquentielle des mesures évite la concurrence. La ligne historique en `-j4` décrit une exécution passée. Ne pas la réécrire comme si elle avait été séquentielle.

Ordre recommandé pour la reprise, figer les références et les témoins, ajouter les contrôles ciblés, évaluer les appels SNES et corriger le trajet UxROM, puis extraire les passes communes une par une. Les extensions de compatibilité peuvent avancer indépendamment du chemin critique de performance.
