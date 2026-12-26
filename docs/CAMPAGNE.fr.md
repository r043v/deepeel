# Campagne autonome

`deepeel ROM` supervise des processus à un worker : films TASVideos, attract, essais manette, fourches depuis des
instantanés. Il fusionne leurs couvertures dans `<jeu>.deepeel/`. Les chiffres cités ici sont des observations de
l'outil sur des essais ponctuels, pas des gains établis. Réglages : `src/explore/campaign.h`.

## Ordonnancement

- Les tâches sont rangées par octets neufs attendus par seconde CPU (technique, score, voisinage temporel). Un
  lancement sur huit revient à la technique la moins servie.
- Les admissions dépendent des cœurs, de la RAM disponible et de la pression d'E/S ; une fenêtre SDL montre la
  couverture et les workers.
- Un instantané de film porte les blocs ROM accédés pendant sa fenêtre (blocs de 64 octets, `snapshot-index/`).

## Cibler un trou

- À la main : `deepeel ROM --snap-target OFFSET [--out DIR]` classe les états par distance à l'adresse, puis par
  score ; on reprend ensuite avec `explore --from-state`. La distance vaut 0 quand le bloc accédé recouvre la cible :
  elle est précise à 64 octets près.
- Automatiquement : les accès à 512 octets ou moins d'un trou servent de point de départ (`--snap-radius N`). La part
  des admissions ciblées monte quand il reste moins à résoudre (au plus 1 sur 8 au-delà de 50 %, 1 sur 4 entre 20 et
  50 %, 1 sur 2 à 20 % ou moins). Un secteur de 1 Kio qui échoue deux fois attend une nouvelle preuve.
  `DEEPEEL_SNAP_TARGETS=0` désactive.
- Sur Game Boy, les suites d'au moins 64 octets `00` ou `FF` sont marquées « remplissage probable » au départ ; une
  observation dynamique prime toujours.

## Domaines d'index

Objectif : apprendre les valeurs que prend une variable d'index et essayer les valeurs intermédiaires
(`src/explore/index_domain.h`, `index_probe.h`, option `--no-index-replay`).

- Une borne est une valeur rencontrée : elle ne prouve ni la continuité du domaine ni la validité d'un pointeur.
- Les sondes tournent dans un clone et ne publient ni état, ni couverture, ni origine de copie. Sans clone, pas de
  sonde : recharger l'état dans la machine principale a été essayé et retiré (la sérialisation pouvait différer après
  restauration sur Super Mario Land et Mystic Quest).
- Fenêtre : 128 pas et 32 lectures ROM ; 1 024 sites et 1 024 pistes ; 512 essais, sauf avec `--unbounded`.
- Lignes des index, toutes `suspect` : `H` (trou régulier), `I` (adresse lue en changeant l'index), `J` (première
  divergence de chemin après le lecteur). Elles guident l'ordonnanceur, jamais la carte.

## Rejeux sans touches

Sur Game Boy, un instantané de film sur seize alimente un essai manette relâchée (au moins 28 800 trames, arrêt après
18 000 trames sans découverte) pour laisser expirer les minuteurs du jeu. Sur Super Mario Land 2091M, neuf essais ont
apporté 32 octets (observation de l'outil).

## Scouts

Une palette différente ne prouve aucune progression : le superviseur mesure le gain à la fusion et cesse les relances
au premier passage sans code neuf.
