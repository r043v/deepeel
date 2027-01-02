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

## 2026-12-27 : INT, ports et registres de segment traduits, accès plats

- m0boy traduit `INT imm8`, `IN`/`OUT`, `MOV`/`POP` vers un registre de segment et `PUSH` d'un registre de
  segment. Ils restaient à l'interpréteur ; le test `dos_end_to_end` de m0boy vérifie qu'aucun ne revient
  comme manque après régénération.
- Accès mémoire de 2 ou 4 octets entièrement dans la RAM plate : un seul accès hôte au lieu d'une boucle
  par octet avec test à chaque tour ; la parité passe par `__builtin_parity`.
- `bench_dos` : 68,56 instructions hôte par instruction invitée avant, 67,23 après la traduction des
  instructions, 36,24 après les accès plats (336 à 337 pour l'interpréteur).
- Reste : les drapeaux sont calculés par chaque instruction arithmétique, sans analyse de vivacité, et le
  tic d'horloge est compté instruction par instruction.


## 28/12/2026 : drapeaux paresseux, ticks locaux et segments plats

- Profil `perf` de `bench_dos` : `cpu->ticks` était lu et écrit à chaque instruction, chaque
  accès mémoire refaisait les contrôles de segment et de RAM directe, et chaque opération
  arithmétique calculait tous les drapeaux. Le compteur de ticks reste désormais dans le
  registre local `ticks_` de la région (écrit/relu aux sorties, services, ports et horloge) ;
  `flat0_`…`flat5_` sont calculés une fois par région et mis à jour après un chargement de
  segment, les accès plats évitent `dos_gen_mem_ok` et l'addition de base (un offset proche de
  4 Gio reprend le chemin contrôlé) ; `DosGenLazy` (emplacements CF et autres) matérialise les
  drapeaux arithmétiques à la demande via `dos_gen_lazy_need` aux `Jcc`, aux helpers qui les
  lisent et à la sortie de région, donc au budget `--steps` près.
- Mesures `perf stat -e instructions:u`, fixture LE `loop_count` 500 000/1 000 000 :
  sans LTO 38,53 → 22,29 (interpréteur 355,63) ; avec le LTO par défaut du script 36,24 →
  19,29 (interpréteur 337,13). Reculs/trade-offs : code généré plus gros (descripteur de
  drapeaux et test de borne par accès), aucune régression mesurée sur le banc ni sur
  `dos_x86_test`.
- Tests : `dos_random` (nouveau, 6 graines, 9 budgets de pas dont des arrêts en pleine boucle,
  empreintes et RAM identiques à `--interp`), `dos_end_to_end`, `cov_loop_dos` verts.

## Publication : le mode réel passe au natif traduit (31 décembre 2026)

`deepeel programme.com|.exe` construit désormais l'hôte traduit par `m0recomp` en mode réel aussi ;
l'hôte interprété reste le repli annoncé si la construction échoue.

## Instructions réelles manquantes (31 décembre 2026)

L'interpréteur x86 réel s'arrêtait (`UNSUPPORTED`) sur des instructions courantes, désormais implémentées dans
m0boy (`targets/dos/runtime/dos_x86.c`) : appels et retours lointains (9A, CA, CB, groupes FE/FF), LES/LDS,
ENTER (niveau 7 au plus : au-delà, le tampon d'écriture de 32 octets ne suffit pas, l'arrêt reste explicite),
XLAT, CMC, INT3/INTO, DAA/DAS/AAA/AAS, AAM/AAD. Le traducteur les laisse au repli interpréteur.

Vérifications : `tests/test_dos_real_random.py` (nouveau, CTest `dos_real_random`) compare l'hôte traduit à
`--interp` sur des programmes COM aléatoires (16 graines sur 16 identiques) ; DAA/DAS/AAA/AAS comparés au
processeur réel en mode 32 bits sur toutes les valeurs de AX et états CF/AF (0 divergence) ; `dos_end_to_end`,
`dos_real`, `dos_random`, `x86_decoder` et `dos_window_state` passent.

## EMS, XMS, timer LE et comparaison avec le natif (2 janvier 2027)

La machine DOS sert l'EMS et le XMS en mode réel et IRQ0 en mode protégé (runtime m0boy) ; le PSP porte la ligne de
commande vide en `80h`/`81h`. Détails et vérification : [RECOMPILATION-WS-DOS](../RECOMPILATION-WS-DOS.fr.md).
Ajouts du même jour : sortie console (`02h`, `09h`, `40h`), `INT 10h` des modes 3 et 13h en mode réel, EMS/XMS réservés
aux images compactées.

## 02/01/2027 : optimisations communes avec WonderSwan

- Régions formées par appels et boucles (plafond 128), `CALL`/`RET` proches et itérations `REP` restant dans la
  fonction C ; utilitaires x86 communs avec WonderSwan. `dos_call` : 181,20 puis 34,69 instructions hôte par
  instruction invitée ; `dos_rep` : 379,75 puis 65,15. Détail :
  [RECOMPILATION-WS-DOS.fr.md](../RECOMPILATION-WS-DOS.fr.md).
