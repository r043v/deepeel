# Déclarer l'état à capturer (`dsy4/domain_map.h`, dépôt desync)

Un émulateur ne fabrique plus de tampon de capture : il **déclare** ce qu'il possède, une fois, et deepeel assemble,
encode, filtre et nomme. Même API pour les 16 plateformes.

```c
DpDomainMap *map = d->dp.dmap = dp_dm_new();
DpDm *z = dp_dm_domain(map, "m68k_regs");
dp_dm_pre(z, rafraichir, d);                    // remplit un scratch (valeurs dérivées), une fois par capture
dp_dm_array(z, "d", regs.d, 4, 8);              // 8 valeurs u32
dp_dm_field(z, "sr", &regs.sr, 2, 2);           // valeur hôte -> 2 octets stockés
dp_dm_bytes(dp_dm_domain(map, "wram"), "wram", ram, sizeof ram);   // en place, aucune copie
dp_dm_when(z, &drapeau);                        // domaine présent seulement si *drapeau != 0
```

| Besoin | Appel |
|---|---|
| mémoire brute fixe | `dp_dm_bytes` (fusionnée avec la précédente si contiguë ; seule : lue en place) |
| valeur, tableau, membre de structures | `dp_dm_field`, `dp_dm_array`, `dp_dm_strided` (largeur source ≠ stockée, ordre d'octets via `dp_dm_order`) |
| adresse qui change (image courante) | `dp_dm_bytes_at(&ptr, len)` |
| longueur qui change (rangées d'événements) | `dp_dm_bytes_var(&ptr, &len)` ; vide = domaine absent |
| **callback au lieu d'une adresse** | `dp_dm_fill(len, fn, ctx)` : l'émulateur écrit dans le tampon de deepeel ; `dp_dm_view(fn, ctx)` : il renvoie pointeur + longueur (lu en place s'il est seul) |
| valeur calculée | `dp_dm_pre` + scratch, ou `dp_dm_fill` |
| remise à zéro par trame | `dp_dm_after` |

Ce que deepeel fait derrière : plan compilé une fois (champs contigus fusionnés en un `memcpy`), domaines non demandés
(`DEEPEEL_DSY_DOMAINS`, hash d'état) jamais assemblés, un hook `pre` partagé exécuté une fois par capture, noms de champs
écrits dans `<capture>.map` et utilisés par `deepeel desync` (`first at +0000  (cycle)`).

Neo Geo est le premier migré (`src/mach/neogeo_dsy.c`, `dp_ng_declare`). Le passage a corrigé un débordement de l'ancien
encodeur (`rtc_serial` écrivait 33 octets dans `video_ctrl[32]` et écrasait l'octet de poids faible de `clocks`).
Les autres plateformes gardent `m->domains` / `m->dump_dsy` tant qu'elles ne sont pas migrées ; `m->dmap` a priorité.
