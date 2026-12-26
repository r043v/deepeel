# DOS : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 0.585.0 : limite DOS consignée, test natif DOS bout en bout

- `docs/DOS.fr.md` consigne la seule exception de la chaîne ROM → binaire :
  DOS n'a pas d'émetteur x86 dans m0boy, donc la publication est un hôte
  natif interprété (`dos_native_host` + programme + `run.sh`), pas un binaire
  recompilé. Toutes les autres plateformes de campagne passent par m0recomp.
- `tests/dos_native_chain.sh` construit la publication DOS depuis la fixture
  et exécute `run.sh --steps 100` : `steps=6 stopped=1`.
- `desync phase` imprime désormais les plages exclues de l'état TAS, pour que
  la normalisation figure dans le rapport et pas seulement dans la commande.
