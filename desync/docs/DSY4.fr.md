# DSY4 — format de capture de desync

DSY4 est **le seul format** de capture de `desync` et de `deepeel` (écriture et lecture) : DSY1, DSY2 et DSY3 sont retirés. Il couvre tout ce que
les anciens faisaient : capture alignée sur les trames du film (`--dsy FILE`) ou libre (`--dsy-free FILE`), intervalle d'instantané
(y compris 1 = chaque trame complète), domaines choisis, index, diffs, capture intra-trame. Les producteurs externes qui ne peuvent pas
lier l'écrivain (hooks Lua, patchs d'émulateurs, petits outils) écrivent un flux **DRP1** (`include/dsy4/refpipe.h`, `include/dsy4/drp_out.h`) dans
un tube ou un fichier ordinaire ; `desync ingest FLUX OUT.dsy --aligned` en fait la capture DSY4. Lecture Python : `tools/dsy4read.py`. Une capture est une suite
d'**enregistrements** (un par trame, ou par tick pour une capture intra-trame), chacun portant des **blocs** (un par domaine capturé :
`wram`, `vram`, `vdp2reg`, `sh2`…). Les domaines, leurs classes et leurs niveaux sont déclarés une seule fois par plateforme
(voir `DESYNC.fr.md`).

## Disposition

```
"DSY4"  u8 aligné  u32 intervalle d'instantané  u32 longueur du méta  méta (texte)
enregistrement : u32 trame  u16 nombre de blocs  u8 drapeaux (bit 0 = instantané)  u64 tick (0 = frontière de trame)
bloc           : u8 longueur du nom  nom  u8 type  u8 codec  u32 longueur logique  u64 hash
                 type 0 complet | 1 pages | 2 inchangé (en-tête seul)
                 pour 0 et 1 : u32 taille de charge  [u32 taille compressée]  octets
pied de page   : table d'index « DSIX » (reconstruite par balayage si absente)
```

- **Instantané** : tous les N enregistrements (`DEEPEEL_DSY_SNAP`, défaut 240) chaque bloc est écrit en entier ; entre deux, un bloc n'est
  écrit que **par pages de 256 octets** (bitmap de pages modifiées + pages XOR contre l'image précédente), puis compressé en zstd
  (`DEEPEEL_DSY_ZSTD`, défaut 3). Un bloc identique à l'image précédente tient dans son seul en-tête.
- **Hash 64 bits** de chaque bloc, dans le flux : comparer deux captures sans rien décoder (`desync hashdiff`).
- **Méta** : texte `clé=valeur` (`producer=`, `platform=`) suivi de la carte des domaines (`#tag NOM classes niveau`) et des types
  (`#base`, `#type`, `#f`, `#at`, voir « Contenus typés » dans `docs/DESYNC.fr.md`). La capture se décrit elle-même : un diff étiquette
  les octets (`TVMD.DISP 0->1`) sans le code de la plateforme. Une capture d'oracle reçoit la même table par `desync ingest --platform NOM`.
- **Index** : chaque enregistrement indique s'il est un instantané ; sans pied de page (capture tuée), `dsy_rebuild_index` balaie les
  en-têtes. Saut à une trame : `desync A B --from TRAME` (instantané précédent, puis rejeu des différences).

## Commandes

| Commande | Rôle |
|---|---|
| `desync info FILE [--verify]` | format, méta, trames, instantanés, octets stockés/logiques par domaine ; `--verify` décode tout et vérifie les hashs |
| `desync hashdiff A B [--domain a,b] [--lines N]` | par domaine, plages de trames dont le hash diffère (ne lit que les en-têtes) |
| `desync A B [--domain D] [--from F] [--window N] [--persist N --until F] [--lag-b N] [--search N]` | première divergence d'octets, étiquetée par le typemap ; octets persistants ; décalage de trames (`--lag-b N` : B est N trames derrière A) ; recherche d'un décalage de trames |
| `desync pack IN OUT` | redécoupe une capture DSY4 (`--snap N`, `--aligned`) |
| `desync ingest [--platform NOM]` | écrit un DSY4 depuis un flux d'oracle externe |

## Sélection : ce qui entre dans la capture

Un seul sélecteur (`include/dsy4/select.h`) pour les domaines capturés, les types d'événements et les domaines comparés : `NOM`, `.classe`,
`#niveau` (ce niveau ou plus), `-exclusion`, `TERME@DE-A` (plage de trames). `--capture RÈGLES` (ou `DEEPEEL_DSY_DOMAINS`) le fixe.
Défaut Saturn sans `--capture` : le tier général `#notice` (mémoires, pas les registres ni les CPU) et **sans** bloc `image` ; un dump de divergence
du flight recorder garde tous les domaines. Le bloc `image` (215 Ko par trame) double les `.scr` : il faut le nommer ou `*`.

## Mesures

505 trames Saturnus, instantané tous les 240 : DSY3 5,50 Mo, DSY4 5,12 Mo (zstd 3), 4,91 Mo (zstd 15). Le gain vient surtout de la sélection
des domaines (le bloc `image` faisait 60 % d'une capture NiGHTS de 8 620 trames : 327 Mo sur 542 Mo) ; un flux zstd continu par domaine
gagnerait encore 25-35 % mais interdirait de sauter un domaine non demandé : non retenu. Ce sont des observations de l'outil.

## Limites

Un domaine reste une suite d'octets ; le typemap en nomme des zones sans déclarer le domaine entier. Un oracle n'expose que ce que son code
publie : l'oracle Saturnus local émet les six mémoires et `vdp2reg` (SCU, SMPC, VDP1reg, CPU : à brancher).
