# Référence Saturnus de watch

Depuis la racine, lancer `tools/saturn_ref/build.sh` avec les objets instrumentés
de sat221 déjà compilés dans `output/nights/ref/waterbox/ss/obj`.
Le producteur par défaut est `output/nights/satref`. Le premier argument permet
de choisir un autre chemin pour `--reference-producer`.
Recompiler également deepeel pour transmettre la langue des films numériques.

Le lecteur suppose un fichier brut de 2 352 octets par secteur et par piste,
avec INDEX 01. Le sous-canal Q est synthétisé. Le port 2 est numérique.
Le port 1 utilise le format numérique ou 3D indiqué par SAT1.

Pour Clockwork Knight USA, film TASVideos 4236M, comparer le décompte à 42 625,
la cinématique à 42 800 et la victoire à 50 667. Avec le BIOS US 1.00a et
le CUE 3S, le rejeu de contrôle du harnais corrigé rejoint la vidéo publiée
sur les 32 captures entre 43 000 et 50 667. Le BK2 reste inchangé.

## Enregistrement local de la fenêtre Saturn

Pour une manette numérique, convertir la bande de 8 octets par trame au format
SAT1 du producteur. Utiliser la sauvegarde **de départ** et une sortie neuve.

```sh
python3 tools/saturn_ref/window_pads.py course.pads course.nvram.start course.sat1 --lead-in 0
python3 tools/saturn_ref/test_window_pads.py
```

Passer le résultat à `DEEPEEL_SAT_MASKS`. Le paramètre `--lead-in` ajoute des
trames neutres pour le BIOS. Mesurer ce décalage avec `deepeel desync screens`
et contrôler sa stabilité en jeu. La conversion reprend la langue et l’horloge
UTC. Elle exige une RAM de sauvegarde formatée vide identique à celle créée par
Saturnus et refuse les autres réglages SMPC, les bandes 3D et les temporisations
supplémentaires. Elle ne modifie aucun fichier d’entrée.
