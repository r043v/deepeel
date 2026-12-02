# Audit de `deepeel desync` (0.472.0)

État relevé dans le code, sans mesure sur ROM réelle. Les chemins Wine, lsnes natif
et Gambatte n'ont pas été exécutés pendant cet audit.

## Ce qui est générique aujourd'hui

- Le format DSY2 (domaines nommés, taille libre) et ses comparateurs `inspect`,
  `timeline`, `first`, `timing`, `trace-cmp`, `explain` ne connaissent aucune plateforme.
- `desync run` accepte 14 plateformes dans sa table (`PLATFORMS`), mais ce sont
  seulement les lignes de commande du côté m0boy.

## Faiblesses

1. **Les capacités sont codées en dur dans `desync_run.c`** : `streq(platform, "snes")`
   apparaît 9 fois (reprise, `--batch`, `--timing-trace`, `--boot`, `--compat`, ancre de
   trame, états de référence). Une nouvelle plateforme exige de modifier ces tests.
2. **Seuls GB/GBC et SNES exportent des domaines** (`dump_dsy`). Les autres machines
   retombent sur un unique bloc `wram` (`work_ram_base`) : ni VRAM, ni registres, ni OAM.
3. **Le trace de timing n'existe que sur SNES** (`timing_trace.h` n'est inclus que par
   `snes_machine.c`). `first`, `timing` et `explain` sont génériques, mais rien d'autre ne
   produit leur entrée. `explain` n'a qu'une table d'adresses (`snes`/`wram`).
4. **Références** : seuls Gambatte (GBC) et lsnes/bsnes/Snes9x/BizHawk (SNES) sont pilotés.
   Les autres ont des producteurs isolés (`bizhawk_dsy`, `lr_dsy`, `nes_dsy`…) hors du pipeline.
5. **Lecteurs DSY dupliqués** : `desync.c` (`rec_read`), `desync_trace.c` (`Cap`),
   `desync_explain.c` (JSON par `strstr`) et `desync_run.c` (`inspect` relance un processus
   `deepeel`). `dpjson` existe mais `explain` ne s'en sert pas.
6. **`inspect` est binaire** : premier octet différent d'un seul domaine, sans masque
   (`--ignore` n'existe que pour le format DSY1), sans critère d'écart soutenu, sans les
   autres domaines de la même trame. La session ne distingue pas bruit et divergence réelle.
7. **Constantes enfouies** dans `auto_trace` (tolérance 8, dérive 12/4, trois passes) et
   dans le protocole d'environnement (`DEEPEEL_DSY_*`, `DEEPEEL_NATIVE_*`), non versionné.
8. **Couverture de test** : trois tests (`desync_finder`, `desync_inspect`,
   `desync_tracecmp`). `run`, `snes-reference`, `gambatte-reference`, `explain` et
   `timing` ne sont couverts par aucun ctest, faute de ROM dans le dépôt.
9. **Deux formats** DSY1 (comparateur `desync A B`) et DSY2 (le reste).

## Valeurs par défaut corrigées dans cette version

| Option | Avant | Maintenant |
|---|---|---|
| `--platform` | `gbc` toujours | déduite de l'extension de la ROM (et du drapeau CGB pour `.gb`) ; erreur explicite sinon |
| `--out` | obligatoire | `output/desync-<nom du film>` |
| `--frames` | obligatoire | tout le film (nombre de trames de l'API TASVideos) |
| `--auto-trace` | désactivé | activé quand il est réalisable (SNES, pilote fourni, hors `--boot`) ; `--no-auto-trace` pour l'éteindre |
| `--state-every` | 0 | 600 quand `--auto-trace` est actif (hors `--batch`), pour que la reprise ne rejoue pas depuis la trame 1 ; 0 sinon |
| enregistreur de vol m0boy | forcé à 0 (`--flight-mb 0`) | défaut du noyau (32 Mio), réglable par `--flight-mb N`, 0 le coupe |
| fenêtre de `desync A B` (DSY1) | 8 trames | 32 trames |

## Propositions, par ordre de rentabilité

1. **Table de capacités par plateforme** (domaines par défaut, ancre de trame, support
   timing/reprise/lot, table d'adresses `explain`, pilotes de référence). Elle remplacerait
   les `streq("snes")` et ferait d'une nouvelle plateforme une ligne de table.
2. **Un seul lecteur DSY** (`dsy_reader.[ch]`) partagé par `inspect`, `timeline`, `explain`
   et `run`, avec le mode « en cours d'écriture » ; `inspect` appelé comme fonction.
3. **`inspect` avancé** : `--ignore domaine:lo-hi` (piles, octets volatils), `--sustain N`,
   tous les domaines divergents de la première trame, nombre d'octets, classe
   (transitoire ou soutenue) dans `report.json`.
4. **`dump_dsy` et trace de timing pour MD, NES, PCE, GB** : le format TSV est déjà
   indépendant du CPU (colonnes nommées) ; chaque machine doit seulement l'émettre.
5. **Pilotes de référence génériques** : un contrat `--identify`/protocole 1 existe déjà
   (`--source-driver`) ; brancher `bizhawk_dsy` et `lr_dsy` dessus.
6. **Réglages de `auto_trace` en options** (`--trace-tolerance`, `--trace-drift`) et
   protocole d'environnement versionné dans la doc.
7. **Tests de bout en bout** sur fixtures générées (le dépôt n'a pas de ROM) : un jouet
   par plateforme qui produit deux DSY2 connus, pour couvrir `run`, `explain` et `timing`.

## État d'avancement des propositions (0.473.0)

| # | Proposition | État |
|---|---|---|
| 1 | Table de capacités | fait pour `run` (`CAPS`) et `explain` (`ADDRESS_MAP`, 10 plateformes). Les domaines par défaut restent dans `DEFAULT_DOMAINS_*` |
| 2 | Lecteur DSY partagé | fait (`dsy_reader`), `run` appelle `inspect` directement ; `desync_explain` lit JSON par `dpjson` |
| 3 | `inspect` avancé | fait (`--ignore`, `--sustain`, `diff_bytes`, `domains`, `persistence`) |
| 4 | `dump_dsy` + trace de timing MD/NES/PCE/GB | **non fait** : touche chaque machine (émission cycle par cycle), à traiter plateforme par plateforme |
| 5 | Pilotes `bizhawk_dsy` / `lr_dsy` sur `--source-driver` | **non fait** : ces outils C externes demandent un build et des essais sur les émulateurs réels |
| 6 | Réglages `auto_trace` + protocole d'environnement | fait (options `--trace-*`, protocole documenté) |
| 7 | Tests sur fixtures | partiel : `desync_inspect` (avancé), `desync_run_opts`, `desync_tracecmp` ; pas de test `explain` ni de `run` de bout en bout |
