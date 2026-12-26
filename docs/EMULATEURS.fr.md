# Émulateurs source des films TAS : liste des révisions suivies

État au 2026-12-24. À mettre à jour à chaque rejeu qui change un statut. Le nom d'émulateur est celui que donne
l'API TASVideos (`deepeel tasdb emu`), jamais l'en-tête du film. Tout ce qui suit est une observation de l'outil,
pas une comparaison avec l'émulateur d'origine, sauf mention contraire.

Statuts : **pris en charge** (un film rejoué jusqu'à la fin du jeu, écran vérifié) ; **partiel** (synchro établie sur
une partie seulement) ; **non vérifié** (rejoué ou rejouable, fin non contrôlée) ; **désynchronisé** ; **désactivé**
(la campagne n'ouvre pas ces films).

## Game Boy / Game Boy Color (campagne autonome)

| Émulateur source | Format | Profil appliqué | Statut | Preuve |
|---|---|---|---|---|
| BizHawk 2.2.1 (Gambatte, DMG, `EqualLengthFrames`) | BK2 | une entrée tous les 70224 cycles, DIV skew | **partiel** | Super Mario Land 5867S : mondes 1 à 3 traversés, vies perdues en 4-3, fin non atteinte (2026-12-11) |
| BizHawk 2.3 / 2.3.0 (Gambatte, CGB) | BK2 | horloge 2.3.x, boot ROM CGB | **pris en charge** | Zelda DX V1.0 : 4017M (100 045 trames) et 4084M (18 698 trames) atteignent la fin du jeu |
| BizHawk 2.3.2 (Gambatte, CGB) | BK2 | idem + `RTCDivisorOffset` du film | **partiel** | Pokémon Crystal : registres alignés sur Gambatte jusqu'à la trame 9 982 (2026-11-23), fin non atteinte |
| BizHawk 2.4.1 (Gambatte, CGB) | BK2 | Gambatte, boot ROM CGB | **non vérifié** | 4929M porte sur la version japonaise de Zelda DX : pas encore rejoué ici |
| BizHawk 2.9.1 (Gambatte, CGB) | BK2 | Gambatte, boot ROM CGB | **non vérifié** | 8500S porte sur la version japonaise de Zelda DX : pas encore rejoué ici |
| BizHawk GBHawk | BK2 | latch manette, phase DIV | **non vérifié** | comparaison de trace non concluante (docs/platform/gbc/COUVERTURE.fr.md, 0.182.1 et 0.218.0) |
| VBA-rr, VBA-rr v22, VBA-rr v23.6 svn480 | VBM | VBA V7 ou V8 | **désactivé** | Zelda DX : désynchronisation (599M, 1462M, 2628M). Voir la note ci-dessous |

Note VBA-rr : désactivation décidée le 2026-11-25 pour la Game Boy (`skip_emulator` dans
`src/profiles/gb.c`) ; les films GBA restent joués pour la couverture, même désynchronisés. Un cas
contraire est connu et reste à reprendre à la réactivation : 2076M, sur la ROM DMG « Link's Awakening » V1.0, profil
VBA V7, déroule ses 13 714 trames jusqu'à la fin du jeu.

## Autres plateformes (rejeu hors campagne autonome, état des dernières mesures)

| Plateforme | Émulateur source | Statut | Preuve |
|---|---|---|---|
| Mega Drive | Gens-rr (GMV) | **partiel** | Sonic 1 et Streets of Rage : alignés sur de longues portions, ruptures connues (Sonic 1843S trame 37 318 ; SoR 1845S après la V-int 20 407) |
| Game Boy Advance | VBA-RR v24 (VBM) | **désynchronisé** | A Link to the Past 2139M : environ 8 600 trames suivies, puis un chargement plus court ici décale la suite (2026-12-24) |
| Game Boy Advance | mGBA (cœur de BizHawk), référence d'exactitude | **aligné** | Mêmes touches que 2139M : 19 005 images sur 19 005 identiques, avec le BIOS de la console et avec les services en C (2026-12-24). Le film VBA lui-même ne s'y rejoue pas jusqu'au bout |
| Game Boy Advance | BizHawk 2.9.1 (mGBA, BK2) | **aligné** | The Minish Cap 6214M, film complet jusqu’à la fin du jeu : 286 443 trames sans décalage face à mGBA 2.9.1, dont 286 031 images identiques au pixel ; 406 des 412 autres sont des scènes à mosaïque (2026-12-24). Profil `BizHawk 2`, BIOS de la console |
| Game Boy Advance | BizHawk 1.12.2 et 1.13.0 (BK2) | **désynchronisé** | Super Mario Advance 2, 5535S et 5559S : écarts dès les premiers chargements |
| PC Engine | BizHawk PCEHawk | **partiel** | Bonk III 4039M, 68 420 trames sans divergence soutenue mesurée |
| PC Engine | BizHawk 2.8 TurboNyma | **désynchronisé** | Shinobi (J) : le film ne se rejoue sur aucun émulateur actuel essayé |
| Saturn | BizHawk 1.6.1 (Yabause, BKM) | **oracles branchés, pas de rejeu validé** | Saturn Bomberman (U) : `tools/saturn_bkm.py` convertit le film en masques ; Yabause libretro (`tools/lr_dsy`, `LR_SATURN=1`, correctif `tools/yabause_dsy.patch` qui exporte HWRAM/LWRAM/VRAM VDP2) et BizHawk Saturnus (`bizhawk_dsy sat`, Mednafen 1.32.1, BIOS de la région du disque : US v1.00a pour Bomberman) produisent un DSY1. Ymir : pas de port libretro, pilote à écrire. Le `.mds` de Bomberman a des secteurs de 2448 octets que BizHawk ne lit pas : cue sur la piste 1 extraite en 2352 |
