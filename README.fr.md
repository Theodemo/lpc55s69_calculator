# Calculatrice scientifique sur NXP LPC55S69 (couche de portage bare-metal)

*[English version](README.md)*

Une calculatrice de type MATLAB qui tourne sans système d'exploitation sur la carte **LPCXpresso55S69** (Arm Cortex-M33, SDK MCUXpresso). L'interpréteur était fourni. Le travail, c'est la **couche matérielle en dessous** :
- un terminal VT100 sur l'UART ;
- une horloge système à 1 ms ;
- la carte SD, avec FatFs et les fonctions de fichiers de la bibliothèque C ;
- des FFT et des cosinus sur le coprocesseur DSP **PowerQuad** ;
- un accéléromètre en I2C.

> **Comment ce projet a été fait.** C'était un TP du module de systèmes embarqués (SEN) de l'ENIB, en février 2024.
> - **Fourni par les enseignants :** l'interpréteur calc (R. Grothmann, E. Bouchare), les pilotes du SDK NXP, FatFs, le pilote LCD et les fichiers de la carte.
> - **Travail de l'étudiant :** la couche de portage, marquée `A COMPLETER` dans la base de départ. Mon code original de 2024 a été perdu.
> - **Ce dépôt :** il part de la base des enseignants (premier commit) et reconstruit cette couche en 2026, avec l'aide d'un assistant de programmation IA.
> - **État :** il compile avec `arm-none-eabi-gcc`, et le code DSP est testé sur PC avec un PowerQuad simulé. Il **n'a pas encore été relancé sur la carte**.

![Couches du firmware](docs/img/architecture.png)

## Ce que fait la couche de portage

| Partie | Fichier | Ce qu'elle fait |
|---|---|---|
| Terminal | `source/sysdep.c` | Console sur l'USART0 à 115200 bauds, avec des tampons circulaires gérés par interruption. Séquences VT100 pour l'éditeur de ligne (curseur gauche/droite, effacement de fin de ligne, effacement de l'écran). Décodage des séquences envoyées par les flèches, Début/Fin, Suppr, Page préc./suiv., Ctrl+flèches et F1–F12. |
| Horloge | `source/sysdep.c` | SysTick à 1 ms. `time()` et `wait(s)`, qu'un appui sur une touche interrompt. Le compteur est gardé sur 23 bits, pour que le temps en secondes reste exact dans un float. |
| Fichiers | `source/sysdep.c` | Détection de la carte SD par interruption. Le montage et le démontage FatFs suivent l'état de la carte. `cd`, `mkdir` et `rm`. Les fonctions newlib `_open`, `_close`, `_read` et `_write` (voir plus bas) font marcher `fopen` et `fprintf` sur la carte SD. |
| DSP | `source/dsp.c` | `pqfft` et `pqifft` : FFT de 16 à 512 points sur le PowerQuad. `pqcos` : cosinus sur le coprocesseur flottant du PowerQuad. |
| Capteur | `source/dsp.c` | `accel()` : l'accéléromètre MMA8652FC sur l'I2C4, dans la gamme ±2 g. Il renvoie `[ax, ay, az]` en g. |

Dans les fonctions newlib, les descripteurs 0 à 2 sont l'UART et les autres des fichiers FatFs. C'est ce qui fait marcher les commandes `mread`, `mwrite`, `dump` et `load` sur la carte SD.

## La FFT sur le PowerQuad

La LPC55S69 intègre le **PowerQuad**, un coprocesseur qui calcule en matériel des FFT, des filtres, des opérations sur matrices et des fonctions transcendantes.

Son moteur FFT travaille en **virgule fixe 32 bits** : le format interne doit être q31 pour les transformées, et float pour tout le reste. Il traite de 16 à 512 points. La calculatrice travaille en float, donc `pqfft` convertit dans les deux sens sans perdre de précision ni déborder :

1. **Mise à l'échelle.** L'entrée est multipliée par la plus grande puissance de deux qui garde `max|x|` sous 2³⁰/N. Une transformée de N points peut grandir d'un facteur N, donc le résultat tient encore dans un int32. L'entrée utilise aussi le plus de bits possible, car les petits signaux sont agrandis.
2. **Gain du moteur.** En virgule fixe, le moteur peut réduire sa sortie pour éviter un débordement. Il le fait d'une puissance de deux qui dépend de la transformée et de la longueur. Plutôt que de le supposer, `pqfft` le mesure une fois par longueur avec une impulsion : la transformée d'une impulsion est plate, et chaque raie vaut l'amplitude de l'impulsion. Le résultat est ensuite divisé par `échelle × gain`.
3. **Signaux réels.** Ils passent par la FFT réelle. Seules les raies 0 à N/2 sont utilisées, et les autres sont reconstruites par symétrie conjuguée, `X[N−k] = conj(X[k])`.
4. **Inverse.** `pqifft` est normalisée par 1/N, donc `pqifft(pqfft(x))` redonne `x`. `pqfft(x)` vaut `N*fft(x)`, car le `fft()` de la calculatrice est normalisé par 1/N.

Le format machine passe en q31 pour chaque transformée, puis revient en float.

## Utilisation

Ouvre un terminal (PuTTY, minicom, screen) sur le port COM virtuel USB de la carte, à 115200 bauds, 8N1.

| Commande | Effet |
|---|---|
| `x=-1:0.1:3; plot(x,(x-1)^2-2)` | trace une parabole sur l'écran LCD |
| `s=zeros([1,256]); s[1:6]=[10,30,10,30,-50,70];` | construit un signal de test de 256 points |
| `S0=256*fft(s); S1=pqfft(s); S0[1:4], S1[1:4]` | compare la FFT logicielle et celle du PowerQuad |
| `max(abs(pqifft(S1)-s))` | mesure l'erreur de l'aller-retour |
| `pqcos((0:11)/12*pi)` | calcule des cosinus sur le PowerQuad |
| `accel()` | lit l'accéléromètre |
| `ls`, `cd`, `mkdir`, `rm`, `dump`, `load` | gèrent les fichiers de la carte SD |

[docs/lab_test_commands.txt](docs/lab_test_commands.txt) contient d'autres commandes de test des enseignants.

## Compilation

Il faut la chaîne Arm GNU et GNU make.

```
make            # build/lpc55s69_calc.axf, .bin et .hex
make test       # tests unitaires du code DSP sur PC
```

Le Makefile reproduit la configuration MCUXpresso : mêmes defines, et un script d'édition de liens ([gcc/lpc55s69_calc.ld](gcc/lpc55s69_calc.ld)) avec la carte mémoire du projet :
- 96 Ko de SRAM pour les données, le tas et la pile ;
- 96 Ko réservés à la pile propre de la calculatrice (`CALC_RAM`) ;
- une zone de mémoire partagée ;
- la RAM privée du PowerQuad, laissée libre.

Pour utiliser MCUXpresso IDE à la place : *File > Import > Existing Projects into Workspace*. Puis compiler, et flasher avec la sonde LPC-Link2 intégrée.

## Tests

`make test` compile le vrai `source/dsp.c` sur PC, avec des imitations dans [tests/host](tests/host) :
- un PowerQuad qui calcule des DFT exactes en virgule fixe. Il tourne avec et sans réduction 1/N de la sortie, et met des valeurs parasites au-dessus de N/2 dans les FFT réelles ;
- un MMA8652 derrière les fonctions I2C ;
- les quelques fonctions de pile de calc qu'appelle `dsp.c`.

Les tests couvrent toutes les longueurs de 16 à 512, des signaux réels et complexes, et des amplitudes de type audio comme très petites. Ils vérifient que :
- `pqfft` correspond à une DFT en double précision, avec une erreur relative sous 1e-5 ;
- `pqifft(pqfft(x))` redonne `x`, avec une erreur sous 1e-4 (2e-5 quand le moteur réduit par 1/N) ;
- le moteur ne sature jamais, et tourne toujours avec le format machine q31 ;
- les vérifications d'arguments, `pqcos` et `accel` se comportent correctement.

N'importe quel compilateur C pour PC convient : `make test HOSTCC=gcc`, ou `make test HOSTCC="python -m ziglang cc"`.

## Non inclus

La base de départ a deux extensions optionnelles, désactivées dans sa configuration. L'essentiel de leur code est absent de la base, et elles ne sont pas reconstruites ici :
- `PCM_ENABLE` : lecture et enregistrement audio avec le codec WM8904 (I2S + DMA), et un filtre temps réel ;
- `MULTICORE_APP` : l'écran LCD piloté par le second cœur Cortex-M33, avec des commandes de dessin envoyées par la mailbox.

## Organisation du dépôt

```
source/                interpréteur calc (fourni), sysdep.c et dsp.c (travail du TP)
board/ device/ drivers/ startup/ CMSIS/ component/ utilities/
                       SDK NXP et fichiers de la carte
fatfs/ sdmmc/ codec/ lcd/
                       FatFs, pile SD/MMC, pilotes du codec audio et du LCD
gcc/                   script d'édition de liens et support newlib pour le Makefile
tests/host/            tests unitaires de dsp.c avec un PowerQuad simulé
docs/                  schéma d'architecture, son script, commandes de test des enseignants
```

## Crédits et licences

- Interpréteur calc : © 1993–2021 R. Grothmann, © 2021–2022 E. Bouchare. Support de cours de l'ENIB ; les droits restent à leurs auteurs.
- SDK NXP MCUXpresso (pilotes, fichiers de la carte, pile SD/MMC, codec, LCD) : BSD-3-Clause ; certains fichiers CMSIS sont sous Apache-2.0.
- FatFs R0.14b : © ChaN, licence FatFs (type BSD).
- Code du TP (les fonctions complétées de `source/sysdep.c` et `source/dsp.c`), `gcc/`, `tests/`, `docs/` et le `Makefile` : Théo de Morais.
