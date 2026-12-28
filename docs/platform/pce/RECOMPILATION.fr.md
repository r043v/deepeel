# PC Engine : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : retour (P3).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : forte : IRQ raster fréquentes.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| PC Engine (HuC6280) | 15 | 73 | 314 | aiguilleur au retour (P3) |


## PC Engine CD : vérification

`tests/test_pce_cd_e2e.py` (m0boy, `pce_cd_end_to_end`) construit un
disque de données synthétique à la construction (quatre secteurs, IPL
chargeant le secteur 2 à `$4000` en RAM CD `$80`, aucun BIOS ni jeu),
enregistre la couverture v1 du harnais interpréteur (offsets de la piste,
adresses CPU, contextes MPR) puis compare le projet précis traduit à
`--interp` : même `run_hash`, même image PPM, même WAV.  Le runtime m0boy
ne porte que le démarrage IPL et la RAM CD `$68-$87` ; la System Card HLE,
le SCSI, l'ADPCM et la CDDA restent dans `pcemach.c` (pont `deepeel` /
`pce_cd_pc`).
