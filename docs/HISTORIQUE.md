# Le parcours de VitaPlay

Toutes les versions publiées depuis le début : pourquoi chacune a été faite, ce qu'elle apporte et ce que ses
tests ont montré. *In English: [HISTORY.md](HISTORY.md).*

VitaPlay part de VitaRPS5 4.2.2, de Mauricio, le 13 décembre 2026. La méthode n'a pas changé depuis : lire les
journaux, trouver une cause, changer une seule chose derrière un interrupteur, jouer sans, avec, puis sans, et ne
garder que ce que les chiffres confirment.

- **Pour utiliser l'appli** : [le guide](GUIDE-FR.md).
- **Dans le détail** : [CHANGELOG.md](../CHANGELOG.md) a les notes complètes de chaque version (en anglais).
- **Pour télécharger** : la page [Releases](https://github.com/LouisF37/VitaPlay/releases) a une page par version.
- **Comment marche chaque changement** : [design/streaming.md](design/streaming.md) et
  [design/psn.md](design/psn.md) (en anglais).

## En un coup d'œil

<!-- table -->
| Version | Date | En un mot | |
|---|---|---|---|
| [**0.1.38**](#0138--écouter-jusquau-bout) | 1er janvier 2027 | Écouter jusqu'au bout | celle à essayer |
| [**0.1.37**](#0137--moins-de-travail-et-des-questions-à-la-ps5) | 31 décembre 2026 | Moins de travail, et des questions à la PS5 | bêta |
| [**0.1.36**](#0136--ce-qui-occupe-le-processeur) | 30 décembre 2026 | Ce qui occupe le processeur | bêta |
| [**0.1.35**](#0135--loin-de-la-box--un-lien-en-retard-pas-perdu) | 30 décembre 2026 | Loin de la box : un lien en retard, pas perdu | bêta |
| [**0.1.33**](#0133--plus-de-rafraîchissement-manqué-et-un-dialogue-plus-fin-avec-la-ps5) | 29 décembre 2026 | Plus de rafraîchissement manqué, et un dialogue plus fin avec la PS5 | bêta |
| [**0.1.32**](#0132--moins-de-travail-par-paquet-chaque-image-un-peu-plus-tôt) | 26 décembre 2026 | Moins de travail par paquet, chaque image un peu plus tôt | bêta |
| [**0.1.31**](#0131--plus-solide-dedans-et-des-tests-qui-se-font-seuls) | 25 décembre 2026 | Plus solide dedans, et des tests qui se font seuls | bêta |
| [**0.1.30**](#0130--un-seul-bouton-connect-un-vrai-menu-en-jeu) | 25 décembre 2026 | Un seul bouton Connect, un vrai menu en jeu | bêta |
| [**0.1.28**](#0128--paquets-en-retard-délai-plus-juste-connexion-plus-rapide) | 22 décembre 2026 | Paquets en retard, délai plus juste, connexion plus rapide | bêta |
| [**0.1.27**](#0127--ce-que-le-vrai-écran-a-montré) | 22 décembre 2026 | Ce que le vrai écran a montré | bêta |
| [**0.1.26**](#0126--bêta-3--tous-les-menus-de-nouveau) | 22 décembre 2026 | Bêta 3 : tous les menus, de nouveau | bêta |
| [0.1.25](#0125--bêta-3--un-débit-qui-tient) | 22 décembre 2026 | Bêta 3 : un débit qui tient | étape |
| [**0.1.24**](#0124--la-refonte-complète) | 20 décembre 2026 | La refonte, complète | bêta |
| [0.1.21](#0121--la-même-allure-pour-tous-les-messages-et-menus) | 20 décembre 2026 | La même allure pour tous les messages et menus | étape |
| [0.1.20](#0120--les-écrans-de-connexion) | 20 décembre 2026 | Les écrans de connexion | étape |
| [0.1.19](#0119--une-animation-de-démarrage) | 20 décembre 2026 | Une animation de démarrage | étape |
| [0.1.18](#0118--les-réglages-en-onglets) | 20 décembre 2026 | Les réglages en onglets | étape |
| [0.1.17](#0117--le-nouvel-accueil) | 20 décembre 2026 | Le nouvel accueil | étape |
| [0.1.16](#0116--de-nouveaux-fonds) | 20 décembre 2026 | De nouveaux fonds | étape |
| [0.1.15](#0115--de-meilleurs-débits-et-deux-nouvelles-mesures) | 20 décembre 2026 | De meilleurs débits, et deux nouvelles mesures | étape |
| [**0.1.14**](#0114--la-bêta-2-complète) | 19 décembre 2026 | La bêta 2, complète | bêta |
| [0.1.13](#0113--bêta-2--le-bon-mot-sur-quit) | 19 décembre 2026 | Bêta 2 : le bon mot sur Quit | étape |
| [0.1.12](#0112--bêta-2--une-allure-à-elle) | 19 décembre 2026 | Bêta 2 : une allure à elle | étape |
| [0.1.10](#0110--bêta-2--le-vrai-délai) | 19 décembre 2026 | Bêta 2 : le vrai délai | étape |
| [0.1.9](#019--bêta-2--répondre-à-la-ps5) | 19 décembre 2026 | Bêta 2 : répondre à la PS5 | étape |
| [**0.1.8**](#018--la-bêta-1-complète) | 14 décembre 2026 | La bêta 1, complète | bêta |
| [0.1.7](#017--bêta-1--le-décodeur-en-deux-temps) | 14 décembre 2026 | Bêta 1 : le décodeur en deux temps | étape |
| [0.1.6](#016--bêta-1--trois-façons-dafficher-les-images) | 14 décembre 2026 | Bêta 1 : trois façons d'afficher les images | étape |
| [0.1.5](#015--bêta-1--un-menu-par-dessus-le-jeu) | 14 décembre 2026 | Bêta 1 : un menu par-dessus le jeu | étape |
| [0.1.4](#014--bêta-1--une-file-plus-longue-pour-le-décodeur) | 14 décembre 2026 | Bêta 1 : une file plus longue pour le décodeur | étape |
| [0.1.3](#013--les-deux-plantages-corrigés) | 14 décembre 2026 | Les deux plantages, corrigés | étape |
| [0.1.2](#012--les-documents-du-projet) | 13 décembre 2026 | Les documents du projet | ne pas installer |
| [0.1.1](#011--une-appli-à-part) | 13 décembre 2026 | Une appli à part | ne pas installer |
<!-- /table -->

*Étape* : publiée en chemin vers une bêta, qui la contient. *Bêta* : un tout, joué et mesuré. Trois
numéros manquent, 0.1.11, 0.1.22 et 0.1.23 : des compilations ratées ou non publiées.

## Ce qui a été gagné

Des chiffres lus dans les journaux d'une Vita, d'une PS5 et d'un Wi-Fi de maison : un ordre de grandeur, pas un
test de laboratoire.

| | Comme dans VitaRPS5 4.2 | VitaPlay | Depuis |
|---|---|---|---|
| Images affichées par seconde, sur 60 | 44 à 49 | 59 à 60 | bêta 1, *Smooth* |
| Délai sur la Vita, du premier paquet au dessin (720p, médiane) | 94 ms | 58 ms | bêta 1, décodeur en deux temps |
| Du bouton au réseau (médiane) | 4,4 ms | 0,28 ms | bêta 2, *Faster Input* |
| Aller-retour mesuré par la PS5 | environ 100 ms | 4 ms | bêta 2, *Heartbeat Reply* |

La première ligne compare les deux applis. Pour les autres, la colonne de gauche est VitaPlay avec le changement
désactivé, c'est-à-dire ce que fait VitaRPS5.

Deux corrections, faites avec la 0.1.33 après avoir comparé 27 sessions de VitaRPS5 à celles de VitaPlay :

- Le délai du tableau est celui du 720p, jusqu'au dessin. En **540p, jusqu'à l'écran lui-même**, sur le même Wi-Fi de
  maison, les deux applis sont à environ 76 ms : *Smooth* a donné la fluidité, pas un délai plus court. (Pour VitaRPS5, une
  part est estimée : son journal ne comptait pas les images que garde son décodeur.) Sur un Wi-Fi calme, *Smooth late draw* a
  mené VitaPlay à 36 ms.
- Une ligne disait que la PS5 demandait encore 7,8 Mbit/s après 15 à 20 minutes, contre 3,8 avant. C'était la meilleure
  session. Dans les autres, elle était descendue entre 2,3 et 4,8 après 25 à 29 minutes : à la maison, la baisse n'est pas
  réglée.

Depuis la 0.1.28, le délai affiché compte aussi l'attente de l'écran lui-même : il ne se compare pas aux chiffres
du tableau.

## Essayé, puis abandonné

| Idée | Essayée dans | Pourquoi elle est abandonnée |
|---|---|---|
| Espacer les appels au décodeur | bêta 1 | aucun effet une fois le décodeur en deux temps activé ; reste dans *Advanced*, désactivé |
| Demander plus tôt une image complète | bêta 2 | la PS5 répond au bout d'une seconde environ, quoi qu'on envoie |
| Cacher toutes les pertes à la PS5 | bêta 2 | le débit tient, mais la PS5 ne voit plus un réseau vraiment saturé ; reste sous *Loss Reports > None*, pour mesurer |
| Ne relancer qu'avec un excellent signal Wi-Fi | bêta 1 | un signal de 80 % ne tient presque jamais dans une maison ; 50 % depuis la bêta 3 |
| Le flou derrière les menus | VitaRPS5 | inutile une fois les fonds redessinés |
| Les fonds Halo, Swell et Crest | 0.1.16 | *Light* suffisait |
| Un grain fin sur les scènes sombres | 0.1.33 | les carrés se voyaient autant, et l'image semblait voilée |
| Le 720p à la vitesse d'origine de la Vita | 0.1.33 | les mêmes carrés, et un décodeur trop lent pour 60 images par seconde |
| Demander à la PS5 un débit plus bas quand le lien est en retard | 0.1.35 | 743 pertes déclarées en cinquante minutes n'ont pas bougé sa cible : VitaPlay se reconnecte à la place |

## Ce qui reste ouvert

- **Le débit sur une longue partie** : à la maison, il tenait une vingtaine de minutes, puis baissait. Les baisses suivent
  les images abîmées. Sur un réseau plus calme il a tenu des heures, même avec un signal très faible. *Late packet wait*
  doit faire ses preuves à la maison.
- **Les images abîmées**, 3 à 9 par minute à la maison : *Late packet wait* a sauvé ailleurs 1 974 images sur 1 977.
- **Loin de la box**, les paquets ne sont pas perdus mais en retard, jusqu'à sept secondes : le sujet de la 0.1.35.
- **Les petits carrés dans les scènes sombres et la fumée** : la PS5 plafonne chaque image. 15 Mbit/s aide les scènes
  chargées ; dans les scènes sombres et calmes elle s'arrête à une qualité fixe, quel que soit le débit.

## Version par version

<!-- versions -->
### Bêta 3 et la suite : un débit qui tient, et le vrai écran

#### 0.1.38 : Écouter jusqu'au bout

1er janvier 2027 · **celle à essayer** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.38) · [notes complètes](../CHANGELOG.md#0138-2027-01-01) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.37...vitaplay-v0.1.38)

**La réflexion :** Une option de la 0.1.37 rendait au processeur ce qu'elle prenait au délai, et un essai a laissé une demi-image verte pendant une demi-minute sans que l'appli s'en aperçoive. Les deux erreurs étaient dans le log, et ont été lues trop tard : le log disait trop peu d'une image jamais arrivée, et rien ne prouvait qu'il avait été lu en entier. La même lecture a trouvé un défaut aussi vieux que Chiaki, qui explique peut-être une partie coupée par la PS5 sur un Wi-Fi faible.

**Ce qu'elle apporte :** Corrigés : Foretold decoder wait, qui suit maintenant la réponse du décodeur ; les réponses de la PS5 sur un mauvais Wi-Fi, lues jusqu'au bout : ce qu'elle a n'est plus renvoyé, ce qui lui manque n'est jamais abandonné. Nouveaux : Mark this moment dans le menu en jeu, un essai qui abîme l'image et s'arrête tout seul, Under 1 % dans Loss reports, la moyenne dans Measure delay. Retirés : Split picture, Fast sending. Et un lecteur pour les logs, qui dit d'abord ce qu'il a lu, ce qu'il ne connaît pas et ce qui manque.

#### 0.1.37 : Moins de travail, et des questions à la PS5

31 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.37) · [notes complètes](../CHANGELOG.md#0137-2026-12-31) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.36...vitaplay-v0.1.37)

**La réflexion :** Le log de la 0.1.36 a enfin dit ce que coûte chaque tâche : ce qui est fait pour rien a pu être nommé, et rejoué sur deux millions d'images déjà enregistrées avant d'écrire une ligne. Côté Vita il reste peu de délai à gagner : de l'appui à l'image, l'essentiel du temps est maintenant celui de la console. D'autres clients demandent la partie à la PS5 de façons que VitaPlay n'a jamais essayées. On ne sait pas ce qu'elle répond : chaque façon est donc un essai, seul, et la partie continue comme d'habitude si elle refuse. Le reste est du confort, et deux cas qui arrêtaient une partie : une image qui ne vient plus, un écran qui s'éteint pendant la connexion.

**Ce qu'elle apporte :** À tester, désactivés : quatre façons plus légères d'attendre le réseau, d'interroger le décodeur, de lire les boutons et d'afficher les statistiques, 15 à 20 points d'un cœur attendus en tout avec le log ; PS5 request, avec Fast sending, Declared bitrate, Sony's settings et DualSense ; Reconnect without picture ; Split picture, un essai d'une minute. Nouveaux : un débit pour chaque Wi-Fi, un son jusqu'à 150 %, une zone morte pour les sticks, une session qui peut être supprimée, la Vita éveillée pendant la connexion, les mises à jour dans le dossier du joueur. Corrigés : le log qui ne dormait jamais, le menu en jeu qui rendait l'image irrégulière, une attente de Faster display qui n'a jamais marché, PS5 un pixel trop à gauche.

**Ce qu'elle a montré :** Le processeur : 74 points d'un cœur avant, 54 après avec les quatre options, dans le même jeu. Mais 4 ms de délai en plus, et une image sur trois qui rate son premier rafraîchissement : Foretold decoder wait interrogeait un peu plus tard à chaque fois. Fast sending : des images qui arrivent deux fois plus vite, 30 par seconde au lieu de 60, et le même délai depuis l'appui. Split picture : le décodeur prend chaque moitié pour une image entière, et la moitié basse restait verte ; décoder avant le dernier paquet n'est pas possible. L'attente du réseau gardée ouverte n'a pas échoué une fois. Trois semaines de logs, 11 millions de lignes, ont ensuite été relues d'un coup : sur un Wi-Fi faible, la PS5 disait ce qu'elle avait reçu, et l'appli n'écoutait pas.

#### 0.1.36 : Ce qui occupe le processeur

30 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.36) · [notes complètes](../CHANGELOG.md#0136-2026-12-30) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.35...vitaplay-v0.1.36)

**La réflexion :** Tous les logs du mois ont été relus, 47 sessions, pour trouver ce qui occupe le processeur pour rien. À 13 Mbit/s et 333 MHz, le cœur le plus chargé est à 50 % : 13 points pourraient être gagnés, 10 n'ont pas de responsable connu. L'étude a aussi corrigé une idée : la première limite au débit est le cœur que la Vita garde pour elle, vers 90 % à 25 Mbit/s, et rien dans l'appli n'y change quelque chose. Cette version ne fait donc que ce qui est sans risque, et mesure le reste avant d'y toucher.

**Ce qu'elle apporte :** Tout ce que contient la 0.1.35, et rien d'autre de visible. La tâche qui reçoit le flux ne demande plus une statistique à chaque réveil et ne prend plus un verrou pour rien : 2 à 3 % du cœur le plus chargé. Le log dit une fois par seconde combien de temps chaque tâche a tourné.

**Ce qu'elle a montré :** L'inconnu est trouvé : dans un jeu à 60 images et 14 Mbit/s, l'appli occupe 77 % d'un cœur, le menu immobile de la PS5 47, et seuls 2 à 3 points restent sans responsable. La surprise venait du log lui-même : 8,5 points, pour une tâche qui ne dormait jamais. Le décodeur était interrogé 19 fois par image, les boutons lus 440 fois par seconde. Loin de la maison, par le lien direct : une PS5 en mode repos réveillée et son image à l'écran en 20 s, l'image en 1,15 s quand la PS5 est allumée et le test du réseau sauté, 18,5 s par PlayStation avec Faster connect, 51 sans.

#### 0.1.35 : Loin de la box : un lien en retard, pas perdu

30 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.35) · [notes complètes](../CHANGELOG.md#0135-2026-12-30) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.33...vitaplay-v0.1.35)

**La réflexion :** Cinquante minutes loin de la box, avec un signal de 8 à 46 %, ont montré qu'un Wi-Fi faible ne perd pas les paquets : ils attendent leur tour dans la box, jusqu'à sept secondes. Trois images seulement étaient irréparables, et pourtant le son s'arrêtait et les boutons ne répondaient plus. La PS5 ne baisse pas son débit pour autant : 743 pertes déclarées ne l'ont pas bougé. VitaPlay mesure donc le retard d'après les numéros que la console donne à ses images et à son son, dit ce que c'est, et peut repartir plus bas. Les neuf crans de débit sont devenus six qui servent chacun à quelque chose, puisque le bon dépend de l'endroit.

**Ce qu'elle apporte :** Des débits de 3, 5, 8, 10, 15 et 20 Mbit/s, chacun avec son usage, modifiables depuis le menu en jeu ; un avertissement avant de se connecter quand le signal est faible pour celui choisi. L'alerte dit Weak Wi-Fi au lieu d'accuser la console, et une partie que la PS5 coupe à cause du lien revient toute seule. À tester, désactivés : Reconnect when late, à un débit plus bas ; Keep damaged pictures ; la réserve de son de VitaMoon ; Skip the network test, 1,5 s de moins pour se connecter de l'extérieur ; 25 Mbit/s. Corrigés : neuf lignes cachées de Test options ; deux défauts de Direct ; un rafraîchissement perdu après le menu en jeu ; Faster display ; les pertes d'une pause déclarées à la PS5 ; le test automatique reprend après une coupure. Retiré : Dark scenes.

**Ce qu'elle a montré :** Pas essayée seule : la compilation attendait une machine, et la 0.1.36, qui contient tout, est arrivée le même soir. Rejouée sur les sessions déjà enregistrées, Reconnect when late agit 59 secondes avant que la PS5 coupe celle qui a été perdue, et jamais dans les cinq autres.

#### 0.1.33 : Plus de rafraîchissement manqué, et un dialogue plus fin avec la PS5

29 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.33) · [notes complètes](../CHANGELOG.md#0133-2026-12-29) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.32...vitaplay-v0.1.33)

**La réflexion :** Les premiers tests de la 0.1.32 ont montré où passe le temps, et un défaut : à la vitesse d'origine de la Vita, Smooth late draw finissait une partie de son travail juste après le rafraîchissement visé. Trois lectures ont donné le reste. L'appli de Sony pour la Vita sort chaque image du décodeur sur un fil à part et parle moins à la console. GreenVita donne l'image du décodeur à l'écran sans la dessiner. Et 1 700 pertes dans les journaux ont montré quand la PS5 répond, et que nous demandions trop souvent. Rien de nouveau n'est activé par défaut : chaque partie doit faire ses preuves, à la maison aussi.

**Ce qu'elle apporte :** Corrigés : Smooth late draw à 333 / 111 MHz ; Connect juste après avoir quitté une partie, environ 7 secondes au lieu de 11 ; le lien direct reconnaît une console appairée plusieurs fois et la réveille ; les menus figés après une partie par PlayStation ; tous les journaux sur la page du téléphone ; une fausse alerte au lancement. À tester, désactivés : Smooth late draw sur Direct, sans la puce graphique ; une marge de dessin automatique ; un grain fin pour les scènes sombres ; un fil pour les images et le mode à délai court du décodeur ; six façons de dialoguer avec la PS5. Bitrate away monte jusqu'à 20 Mbit/s. Le test automatique change de côté toutes les deux minutes et dit quand une option n'a rien eu à faire.

**Ce qu'elle a montré :** Environ cinq heures de jeu par Internet, en 540p, à la vitesse d'origine de la Vita. Smooth late draw est réparé : 7 à 14 pauses par minute au lieu de 110 à 160. Délai sur la Vita : 40 à 44 ms avec lui, 33 à 40 avec Direct, 53 avant ; aucune image coupée. D'un appui à son image dans un menu de la PS5 : 161 à 169 ms au lieu de 196. Light reception : le cœur le plus chargé à 36 % en action là où 58 était attendu, et la PS5 a accordé 20 Mbit/s. Late packet wait a sauvé 1 974 images sur 1 977. Fine grain et le 720p ont été refusés, Faster display n'a rien apporté. Loin de la box, à 15 Mbit/s : le débit a tenu, mais les paquets ont attendu jusqu'à sept secondes, le son s'est arrêté, des appuis ont été perdus et la PS5 a coupé une partie. Trouvé en chemin : neuf lignes de Test options n'étaient jamais affichées.

#### 0.1.32 : Moins de travail par paquet, chaque image un peu plus tôt

26 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.32) · [notes complètes](../CHANGELOG.md#0132-2026-12-26) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.31...vitaplay-v0.1.32)

**La réflexion :** La lecture du code de Chiaki avait laissé ses trouvailles les plus profondes pour une version à part. Un seul fil fait tout pour chaque paquet du réseau, et à 20 Mbit/s il lui faudrait les deux tiers d'un cœur : il pose une question avant chaque lecture, vérifie et déchiffre en C ordinaire, et décode le son en plus. À côté, le décodeur faisait attendre l'écran pendant son travail, et on lui demandait toutes les demi-millisecondes s'il avait fini. Ces parties sont le cœur du flux : chaque nouvelle façon de faire est donc une option, désactivée, qui se vérifie elle-même.

**Ce qu'elle apporte :** À tester, désactivés. Light reception : le même travail sur chaque paquet avec cinq fois moins d'instructions pour son sceau, trois fois moins pour sa clé, et le son sur un autre cœur. Faster display : l'écran n'attend plus le décodeur, qui signale quand son image est prête, et un appui part dès que la Vita le lit. Draw margin : 5 ms au lieu de 7 avant le rafraîchissement de l'écran, pour Picture without smoothing. Corrigés : un nombre qui débordait après quatre heures à 20 Mbit/s, et de la mémoire perdue à chaque session.

**Ce qu'elle a montré :** Deux soirées de jeu loin de la maison, sur un Wi-Fi calme : aucun plantage, connecté en un peu plus de 3 secondes par le lien direct, et la PS5 a demandé 9,7 Mbit/s pendant une heure. La vitesse d'origine de la Vita, 333 / 111 MHz, tient 60 images par seconde avec Picture without smoothing, pour 1 à 3 ms de plus et une batterie qui dure un peu plus. Smooth late draw enlève 4 ms à 444 / 222 (36 ms sur la Vita), mais à 333 / 111 il ratait un rafraîchissement deux ou trois fois par seconde. Late packet wait n'a rien eu à faire : presque aucun paquet perdu. D'un appui à son image, 196 ms : la moitié dans la PS5, un quart en chemin, un quart sur la Vita. De petits carrés se voient dans les scènes sombres.

#### 0.1.31 : Plus solide dedans, et des tests qui se font seuls

25 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.31) · [notes complètes](../CHANGELOG.md#0131-2026-12-25) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.30...vitaplay-v0.1.31)

**La réflexion :** Le code de Chiaki date de 2019 et n'avait jamais été relu ici d'un bout à l'autre. Son cœur, le fichier qui connecte par PlayStation et toute l'appli ont été lus ligne à ligne, en les comparant au chiaki-ng d'aujourd'hui, à VitaMoon et aux journaux. Peu de gros gains, mais beaucoup de petits défauts : un message perdu qui coûte un cinquième de seconde, des attentes sans fin, des menus figés pendant que le réseau répond, des capteurs laissés allumés. Il est aussi apparu que tester une option à la main, toutes les dix minutes, était trop demander.

**Ce qu'elle apporte :** Un message perdu repart après un aller-retour, et la connexion survit à un paquet perdu. Chaque demande à PlayStation a une limite de temps, et Cancel marche à chaque étape. Les menus ne se figent plus, dessinent deux fois moins au repos et suivent plus vite une direction maintenue. Le nom d'une console ne peut plus casser le fichier des réglages. Après un plantage, un appui remet les options à l'essai. À tester, désactivés : Automatic test, qui fait le sans, avec, sans à la place du joueur ; Faster connect, désormais aussi à la maison ; Picture without smoothing ; Speed.

**Ce qu'elle a montré :** Pas encore jouée : la 0.1.32 a été écrite le même soir, à partir de la même lecture du code, et contient tout ce qu'elle apporte.

#### 0.1.30 : Un seul bouton Connect, un vrai menu en jeu

25 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.30) · [notes complètes](../CHANGELOG.md#0130-2026-12-25) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.28...vitaplay-v0.1.30)

**La réflexion :** Les premières soirées loin de la maison ont montré ce qui manquait : trois chemins mènent à une PS5, et il fallait savoir lequel essayer, attendre une minute et deviner pourquoi il échouait. Le reste vient d'une relecture de chaque écran, des autres applis de streaming de la Vita et des journaux : des boutons cachés, des réglages éparpillés sur sept onglets, un délai de Smooth qu'une réparation peut réduire.

**Ce qu'elle apporte :** Connect trouve le chemin tout seul : réseau de la maison, lien direct, puis PlayStation. Il dit ce qu'il fait, et pourquoi quand rien ne marche. Le menu en jeu a la touche PS, le clic du pavé tactile, l'heure et la batterie. Quatre profils règlent l'image en un choix, Settings a cinq onglets, et une console peut être renommée. Les nouvelles versions se téléchargent depuis l'appli ; les journaux arrivent sur un téléphone par son navigateur. À tester, désactivés : Smooth late draw (réparé), Skip repeated pictures, Keyboard for the PS5.

**Ce qu'elle a montré :** Ses options n'avaient pas encore été mesurées à la sortie de la version suivante. Elles y sont inchangées, avec un test automatique pour les mesurer.

#### 0.1.28 : Paquets en retard, délai plus juste, connexion plus rapide

22 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.28) · [notes complètes](../CHANGELOG.md#0128-2026-12-22) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.27...vitaplay-v0.1.28)

**La réflexion :** Trois causes trouvées en lisant les journaux, le code de VitaRPS5 et celui de chiaki-ng : des images abandonnées trop tôt, des images qui attendent environ 31 ms devant l'écran, et une connexion par Internet qui passe son temps à attendre.

**Ce qu'elle apporte :** Six options à tester, toutes désactivées : Late Packet Wait, Extend Damage Reports, Smooth Late Draw, Decoder Catch-up, Faster Internet Connect, Resend Inputs. Toujours actifs : un second essai au réveil de la PS5, une connexion qui survit aux paquets abîmés, un message clair quand un réseau bloque le passage. Real delay compte maintenant jusqu'à l'écran : il affiche donc plus qu'avant pour la même image.

**Ce qu'elle a montré :** Jouer par Internet depuis un autre réseau Wi-Fi fonctionne une fois les ports de la PS5 ouverts sur sa box : 60 images par seconde, 7,3 Mbit/s, environ une minute pour se connecter. Sur un réseau qui bloque le passage, le message ne disait pas quoi faire. Une relecture du code a trouvé un défaut dans Smooth Late Draw, réparé dans la 0.1.30. Les autres options ne sont pas encore mesurées : leurs tests continuent avec la 0.1.30.

#### 0.1.27 : Ce que le vrai écran a montré

22 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.27) · [notes complètes](../CHANGELOG.md#0127-2026-12-22) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.26...vitaplay-v0.1.27)

**La réflexion :** Des photos de la 0.1.26 sur une Vita, écran par écran, ont dressé la liste des corrections.

**Ce qu'elle apporte :** Des ronds nets, des textes qui ne se chevauchent plus, une seule carte par console absente, Controller de retour dans le menu. Statistics Light : images affichées, délai et débit seulement.

**Ce qu'elle a montré :** Se connecte en partage de connexion avec la PS5 en veille ; une connexion par Internet a été mesurée à 49 secondes. Les journaux expliquent la plupart des images abîmées : un paquet de l'image suivante arrive en premier, et l'image en cours est abandonnée alors que ses derniers paquets arrivent en quelques millisecondes.

#### 0.1.26 : Bêta 3 : tous les menus, de nouveau

22 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.26) · [notes complètes](../CHANGELOG.md#0126-2026-12-22) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.25...vitaplay-v0.1.26)

**La réflexion :** Un parcours plus court dans l'appli, tout aligné sur une même grille, et plus rien des écrans de VitaRPS5.

**Ce qu'elle apporte :** Treize écrans dessinés d'abord, puis construits avec un seul jeu de pièces. L'ajout d'une console en trois étapes, Quick settings sur Triangle, la connexion PSN dans les réglages, un seul style de message.

**Ce qu'elle a montré :** Le débit tient maintenant : 7,8 Mbit/s pendant près de 20 minutes, là où la 0.1.24 était descendue à 3,8 ; il baisse encore ensuite (3,5 à 29 minutes, contre 2,3). Vus sur une vraie Vita, les menus avaient des défauts que les dessins ne montraient pas : chiffres mal alignés, ronds crénelés, textes qui débordent. Trop de statistiques par-dessus le jeu.

#### 0.1.25 : Bêta 3 : un débit qui tient

22 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.25) · [notes complètes](../CHANGELOG.md#0125-2026-12-22) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.24...vitaplay-v0.1.25)

**La réflexion :** Tests finis, choix faits : ce qui marche est activé pour tous, ce qui ne sert à rien s'en va.

**Ce qu'elle apporte :** Heartbeat Reply, Smooth Catch-up et Faster Input activés par défaut. Loss Reports : signaler à la PS5 toutes les pertes, seulement celles qui durent, ou aucune. Relaunch now dans le menu en jeu, et un message quand la qualité a baissé. La Vita ne s'endort plus pendant une cinématique.

**Ce qu'elle a montré :** Une étape vers la 0.1.26, où la bêta 3 a été testée en entier.

### La refonte : nouvelles mesures, nouveaux menus

#### 0.1.24 : La refonte, complète

20 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.24) · [notes complètes](../CHANGELOG.md#0124-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.21...vitaplay-v0.1.24)

**La réflexion :** Une version pour trancher les tests de la bêta 2, avec les nouvelles mesures et les nouveaux menus.

**Ce qu'elle apporte :** Des sons courts et discrets dans les menus, désactivés par défaut et jamais pendant un jeu. Tout ce qui précède depuis la 0.1.15, réuni.

**Ce qu'elle a montré :** Les mesures des 21 et 22 décembre ont choisi les réglages par défaut de la bêta 3. Auto Relaunch ne pouvait jamais se déclencher : il demandait un signal Wi-Fi qu'une maison ordinaire n'a pas. Cacher toutes les pertes à la PS5 garde le débit, mais la rend aveugle à une vraie saturation. Des écrans de VitaRPS5 traînaient encore dans les menus.

#### 0.1.21 : La même allure pour tous les messages et menus

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.21) · [notes complètes](../CHANGELOG.md#0121-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.20...vitaplay-v0.1.21)

**La réflexion :** De nouveaux écrans et d'anciens messages côte à côte : l'appli avait l'air inachevée.

**Ce qu'elle apporte :** Le même cadre blanc, les mêmes boutons et les mêmes cartes sombres partout, menu en jeu compris.

**Ce qu'elle a montré :** Une étape vers la 0.1.24. Les 0.1.22 et 0.1.23, compilées le même soir, n'ont pas été publiées.

#### 0.1.20 : Les écrans de connexion

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.20) · [notes complètes](../CHANGELOG.md#0120-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.19...vitaplay-v0.1.20)

**La réflexion :** Pendant la connexion, le joueur doit voir ce qui se passe et pouvoir annuler.

**Ce qu'elle apporte :** Connecting montre la console, chaque étape et ce que sera le stream ; Rond annule. Reconnecting tient en une carte.

**Ce qu'elle a montré :** Une étape vers la 0.1.24, où la refonte a été testée en entier.

#### 0.1.19 : Une animation de démarrage

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.19) · [notes complètes](../CHANGELOG.md#0119-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.18...vitaplay-v0.1.19)

**La réflexion :** Le démarrage était encore celui de VitaRPS5, et l'attente devait servir : l'animation couvre le chargement.

**Ce qu'elle apporte :** Le logo se dessine, puis rejoint sa place en haut de l'accueil.

**Ce qu'elle a montré :** Une étape vers la 0.1.24, où la refonte a été testée en entier.

#### 0.1.18 : Les réglages en onglets

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.18) · [notes complètes](../CHANGELOG.md#0118-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.17...vitaplay-v0.1.18)

**La réflexion :** Trop de réglages dans une seule liste, et certains changeaient de valeur au passage des flèches.

**Ce qu'elle apporte :** Six onglets, une explication à côté de chaque réglage, une liste pour chaque choix avec la valeur conseillée signalée.

**Ce qu'elle a montré :** Une étape vers la 0.1.24, où la refonte a été testée en entier.

#### 0.1.17 : Le nouvel accueil

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.17) · [notes complètes](../CHANGELOG.md#0117-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.16...vitaplay-v0.1.17)

**La réflexion :** Jouer doit demander un seul appui, et les flèches ne doivent jamais changer une valeur par surprise.

**Ce qu'elle apporte :** Un menu toujours présent, la console en grande carte avec Connect déjà sélectionné, la liste des parties, une page d'aide. Les flèches ne font que se déplacer, Croix agit, Rond revient, L et R changent de section, et tout marche aussi au doigt.

**Ce qu'elle a montré :** Une étape vers la 0.1.24, où la refonte a été testée en entier.

#### 0.1.16 : De nouveaux fonds

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.16) · [notes complètes](../CHANGELOG.md#0116-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.15...vitaplay-v0.1.16)

**La réflexion :** Ce qu'il restait de VitaRPS5 à l'écran se voyait surtout derrière les menus.

**Ce qu'elle apporte :** Light, Halo, Swell et Crest, à la couleur du thème, à côté des vagues de VitaRPS5. Un interrupteur fige l'image.

**Ce qu'elle a montré :** Seuls Light et les vagues de VitaRPS5 ont été gardés, dans la 0.1.25.

#### 0.1.15 : De meilleurs débits, et deux nouvelles mesures

20 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.15) · [notes complètes](../CHANGELOG.md#0115-2026-12-20) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.14...vitaplay-v0.1.15)

**La réflexion :** Loin de chez soi, trois réglages sur six donnaient le même débit. Et le délai que ressent le joueur, du bouton à l'image, n'était mesuré nulle part.

**Ce qu'elle apporte :** Max+ (8 Mbit/s), et Away Bitrate, un choix à part pour Internet. L'aller-retour du réseau dans les statistiques. Measure delay, dans le menu en jeu : le temps entre un appui et son image, séparé entre la PS5 avec le réseau, et la Vita.

**Ce qu'elle a montré :** Une étape vers la 0.1.24, où ce travail a été testée en entier.

### Bêta 2 : parler à la PS5

#### 0.1.14 : La bêta 2, complète

19 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.14) · [notes complètes](../CHANGELOG.md#0114-2026-12-19) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.13...vitaplay-v0.1.14)

**La réflexion :** Une seule version pour tout tester : chaque nouveauté a son interrupteur, désactivé, pour ne changer qu'une chose à la fois.

**Ce qu'elle apporte :** La même appli que la 0.1.13, mise au propre pour les tests.

**Ce qu'elle a montré :** Tranché dans les deux jours suivants, avec la 0.1.24. Smooth Catch-up : 4 % du temps en retard d'un rafraîchissement au lieu de 30. Faster Input : 0,28 ms du bouton au réseau au lieu de 4,4. Heartbeat Reply : la PS5 lit 4 ms au lieu d'environ 100. Demander plus tôt une image complète ne sert à rien : la PS5 répond au bout d'une seconde environ, quoi qu'on envoie.

#### 0.1.13 : Bêta 2 : le bon mot sur Quit

19 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.13) · [notes complètes](../CHANGELOG.md#0113-2026-12-19) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.12...vitaplay-v0.1.13)

**La réflexion :** Un bouton doit dire ce qu'il fait.

**Ce qu'elle apporte :** L'aide en bas de l'écran dit « Quit » au lieu de « Open » sur Quit VitaPlay.

**Ce qu'elle a montré :** Une étape vers la 0.1.14, où la bêta 2 a été testée en entier.

#### 0.1.12 : Bêta 2 : une allure à elle

19 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.12) · [notes complètes](../CHANGELOG.md#0112-2026-12-19) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.10...vitaplay-v0.1.12)

**La réflexion :** Deux applis qui se ressemblent se confondent. VitaPlay prend l'allure de VitaMoon, son appli sœur pour les jeux PC.

**Ce qu'elle apporte :** Le logo, la bulle et l'image de démarrage de VitaPlay, les polices Inter et Poppins, de nouvelles icônes, un menu à gauche, la dernière partie sur l'accueil. Le flou du fond disparaît.

**Ce qu'elle a montré :** Une étape vers la 0.1.14. La 0.1.11, premier essai de cette partie, ne compilait pas et n'a jamais été publiée.

#### 0.1.10 : Bêta 2 : le vrai délai

19 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.10) · [notes complètes](../CHANGELOG.md#0110-2026-12-19) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.9...vitaplay-v0.1.10)

**La réflexion :** Le délai affiché par la bêta 1 suivait la dernière image reçue, pas celle à l'écran. Une mesure fausse mène à de mauvais choix.

**Ce qu'elle apporte :** Real delay suit l'image vraiment affichée. Smooth Catch-up saute une image quand l'affichage reste un moment en retard d'un rafraîchissement.

**Ce qu'elle a montré :** Une étape vers la 0.1.14, où la bêta 2 a été testée en entier.

#### 0.1.9 : Bêta 2 : répondre à la PS5

19 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.9) · [notes complètes](../CHANGELOG.md#019-2026-12-19) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.8...vitaplay-v0.1.9)

**La réflexion :** La PS5 demande régulièrement « tu es là ? » et personne ne répondait : elle mesurait un délai d'environ 100 ms sur un réseau qui en prend 4, et retenait son débit.

**Ce qu'elle apporte :** Heartbeat Reply répond tout de suite. Faster Input peut envoyer les boutons deux fois plus souvent. Deux autres tests : demander plus tôt une image complète, et cacher les pertes à la PS5. Les meilleurs réglages de la bêta 1 deviennent ceux par défaut.

**Ce qu'elle a montré :** Une étape vers la 0.1.14, où la bêta 2 a été testée en entier.

### Bêta 1 : le chemin jusqu'à l'écran

#### 0.1.8 : La bêta 1, complète

14 décembre 2026 · **bêta** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.8) · [notes complètes](../CHANGELOG.md#018-2026-12-14) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.7...vitaplay-v0.1.8)

**La réflexion :** La PS5 baisse son débit par grands pas et le remonte par petits : l'image se dégrade au fil d'une partie. Repartir de zéro rend toute la qualité.

**Ce qu'elle apporte :** Auto Relaunch (test) : se reconnecte tout seul quand le débit s'est effondré et que le Wi-Fi va bien. Trois bugs hérités de VitaRPS5 corrigés (#212, #226, #259).

**Ce qu'elle a montré :** Quatre jours de jeu. Décodeur en deux temps : 21 ms dans le décodeur au lieu de 70, et 58 ms sur la Vita au lieu de 94. Smooth : 95 à 98 % des images affichées pendant exactement un rafraîchissement, contre 73 % en Current. Espacer les appels n'apporte rien une fois le décodeur en deux temps activé. Le délai affiché était faux : 9 à 23 ms pour un délai réel de 27 à 94. Et la PS5 croyait le réseau lent : c'est la piste de la bêta 2.

#### 0.1.7 : Bêta 1 : le décodeur en deux temps

14 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.7) · [notes complètes](../CHANGELOG.md#017-2026-12-14) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.6...vitaplay-v0.1.7)

**La réflexion :** Le décodeur de la Vita garde plusieurs images avant de rendre la première. VitaMoon avait trouvé comment sortir chacune dès qu'elle est prête.

**Ce qu'elle apporte :** La même méthode dans VitaPlay, en 720p et moins, désactivée par défaut. Si la Vita la refuse, le décodeur habituel prend le relais dans le même démarrage.

**Ce qu'elle a montré :** Une étape vers la 0.1.8, où la bêta 1 a été testée en entier.

#### 0.1.6 : Bêta 1 : trois façons d'afficher les images

14 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.6) · [notes complètes](../CHANGELOG.md#016-2026-12-14) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.5...vitaplay-v0.1.6)

**La réflexion :** La fluidité et le délai tirent en sens contraire : le choix revient au joueur.

**Ce qu'elle apporte :** Display Mode : Smooth (chaque image, une par rafraîchissement de l'écran), Lowest Latency (la plus récente tout de suite), Current (comme VitaRPS5).

**Ce qu'elle a montré :** Une étape vers la 0.1.8, où la bêta 1 a été testée en entier.

#### 0.1.5 : Bêta 1 : un menu par-dessus le jeu

14 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.5) · [notes complètes](../CHANGELOG.md#015-2026-12-14) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.4...vitaplay-v0.1.5)

**La réflexion :** Comparer deux réglages, c'est passer de l'un à l'autre dans la même scène, sans quitter le jeu.

**Ce qu'elle apporte :** Le menu en jeu : L + R + Start, ou trois doigts sur l'écran. Des statistiques en trois lignes : images affichées, délai sur la Vita, débit.

**Ce qu'elle a montré :** Une étape vers la 0.1.8, où la bêta 1 a été testée en entier.

#### 0.1.4 : Bêta 1 : une file plus longue pour le décodeur

14 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.4) · [notes complètes](../CHANGELOG.md#014-2026-12-14) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.3...vitaplay-v0.1.4)

**La réflexion :** Après un gel du Wi-Fi, les images de la console arrivent toutes d'un coup. Avec de la place pour trois, la plupart étaient jetées et l'image restait abîmée.

**Ce qu'elle apporte :** Jusqu'à une seconde d'images attend le décodeur, au lieu de trois. Si la file déborde quand même, une image complète est demandée tout de suite. Une option de test espace les appels au décodeur.

**Ce qu'elle a montré :** Une étape vers la 0.1.8, où la bêta 1 a été testée en entier.

### Les fondations : une appli à part

#### 0.1.3 : Les deux plantages, corrigés

14 décembre 2026 · **étape** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.3) · [notes complètes](../CHANGELOG.md#013-2026-12-14) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.2...vitaplay-v0.1.3)

**La réflexion :** La bibliothèque C de la Vita ignore certains formats de nombres qui marchent partout ailleurs : les tests sur PC ne pouvaient pas le voir.

**Ce qu'elle apporte :** Les deux plantages corrigés, ainsi que onze autres lignes qui pouvaient en faire autant. Un contrôle automatique refuse maintenant ces formats. Chaque version est publiée avec ses symboles, pour lire un rapport de plantage.

**Ce qu'elle a montré :** La première version jouable. Son journal a donné les chiffres auxquels la bêta 1 a été comparée.

#### 0.1.2 : Les documents du projet

13 décembre 2026 · **ne pas installer** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.2) · [notes complètes](../CHANGELOG.md#012-2026-12-13) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.1...vitaplay-v0.1.2)

**La réflexion :** Plusieurs semaines de travail commencent ici : les règles, le format du journal et la façon de compiler doivent être écrits dès le premier jour.

**Ce qu'elle apporte :** La même appli que la 0.1.1, avec les documents de conception mis à jour.

**Ce qu'elle a montré :** Deux plantages au premier essai : l'un dû à une ligne du nouveau journal, l'autre hérité de VitaRPS5 quand la console refuse de montrer son écran. Ne pas installer celle-ci.

#### 0.1.1 : Une appli à part

13 décembre 2026 · **ne pas installer** · [télécharger](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.1) · [notes complètes](../CHANGELOG.md#011-2026-12-13) · [changements du code](https://github.com/LouisF37/VitaPlay/compare/e0a2fe8...vitaplay-v0.1.1)

**La réflexion :** Améliorer VitaRPS5 sans risque, c'est le garder intact sur la même Vita : pour comparer les deux, et pour revenir en arrière à tout moment. Et rien ne s'améliore sans mesure.

**Ce qu'elle apporte :** VitaPlay s'installe à côté du VitaRPS5 officiel et copie ses réglages une fois : consoles, appairage et connexion PSN suivent. Un journal complet à chaque lancement, adresses Internet publiques masquées. Chaque changement est compilé et testé automatiquement.

**Ce qu'elle a montré :** Le nouveau journal fait planter l'appli environ une seconde après la connexion à la console. Corrigé dans la 0.1.3 : ne pas installer celle-ci.
<!-- /versions -->
