# Fonctionnalités

Tout ce que fait le robot, regroupé par usage. Les détails sont dans chaque guide.

## Jouer

- **Joystick sur le téléphone.** Ouvre la page du robot dans n'importe quel navigateur sur ton Wi-Fi et fais glisser le joystick : la baguette suit, et s'arrête quand tu relâches. En portrait ou en paysage, et plusieurs téléphones peuvent regarder ou jouer en même temps.
- **Curseur de vitesse.** Règle la vivacité de la baguette, entre la vitesse minimale et la vitesse maximale de chaque axe.
- **Session de jeu.** Choisis une durée (de 1 à 60 minutes) et touche **Démarrer** : le robot joue tout seul avec ton chat, avec des mouvements et des pauses au hasard dans tes limites, puis se range. Touche le joystick pour reprendre la main ; **Arrêter** ou **Ranger** y met fin. Elle continue quand tu fermes la page. Le robot doit d'abord être calibré.
- **Programmation.** Des sessions de jeu démarrent toutes seules, avec 8 créneaux au plus, chacun avec ses jours et sa durée. Règle-les dans Réglages → Programmation ; l'écran principal indique quand la prochaine commence.
- **Règles des sessions automatiques.** Elles laissent un temps de repos après chaque session (30 minutes), s'arrêtent à une limite du jour (8 sessions) et peuvent respecter des heures calmes. Tu peux changer ou désactiver chaque règle. Les sessions que tu lances toi-même ne sont jamais limitées.
- **Journal des sessions de jeu.** Infos → Journal liste les 50 derniers événements (démarrée, terminée, arrêtée ou refusée, par quoi et pourquoi) et le nombre de sessions du jour.
- **Caméra (facultatif).** L'image de ta propre caméra IP s'affiche derrière le joystick : MJPEG, JPEG, ou RTSP en H.264. Le robot peut aussi rechercher les caméras ONVIF de ton réseau. Le RTSP et la recherche sont expérimentaux. Voir [Caméra](camera.fr.md).

<details markdown="1">
<summary>Comment se comportent la programmation et l'horloge</summary>

- Le robot n'a pas d'horloge à lui. Il prend l'heure de ton téléphone quand tu ouvres sa page, ou de l'intégration native de Home Assistant quand elle se connecte.
- Après une coupure de courant, la programmation attend que l'un des deux lui redonne l'heure. En attendant, le journal indique il y a combien de temps les événements ont eu lieu, et le nombre de sessions du jour est inconnu.
- Un créneau démarre à la minute exacte, si le robot est calibré et au repos. Un créneau manqué est sauté, jamais rattrapé ; le journal dit pourquoi.
- Le fuseau horaire vient de ton téléphone et se change dans Réglages → Programmation. Le robot suit tout seul les changements d'heure.
- Un interrupteur met la programmation en pause sans supprimer ses créneaux, pour les vacances. Un autre, **Sessions automatiques**, bloque toutes les sessions que le robot lancerait tout seul.

</details>

## Sécurité

- **Limites de course.** La baguette ne dépasse jamais les limites que tu as réglées, d'où que vienne la commande. Avant la calibration, elle reste dans une plage prudente (60° à 120° sur chaque axe).
- **Ranger.** Un grand bouton, toujours visible, ramène la baguette à sa position de repos. Rien ne peut l'interrompre. Les servos sont ensuite relâchés : ils ne grésillent pas et ne chauffent pas.
- **Bouton d'arrêt (facultatif).** Un bouton-poussoir sur le robot, qui range la baguette sans téléphone. C'est un confort, pas un arrêt d'urgence : il ne coupe pas l'alimentation des servos. Voir [Bouton d'arrêt](wiring.fr.md#bouton-darrêt).
- **S'arrête si ton téléphone décroche.** Sans nouvelles du téléphone pendant une demi-seconde, la baguette s'arrête.
- **Mouvements doux.** Des départs et des arrêts en douceur, et pas de saut à la mise sous tension : la baguette rejoint lentement sa position de repos.
- **Code PIN des réglages (facultatif).** Tes invités peuvent jouer et ranger, mais changer les réglages ou le firmware demande le code PIN.

## Installation

- **Installation depuis le navigateur.** Le [flasher web](https://vistorx.github.io/CatWandConnect/flasher/) choisit le bon firmware pour ta carte. Voir [Installer le logiciel](install.fr.md).
- **Le Wi-Fi de deux façons.** Depuis le flasher web, ou depuis le hotspot du robot. Tu peux aussi utiliser le robot sans Wi-Fi, depuis son hotspot.
- **Jamais perdu.** Si ton réseau disparaît, le hotspot revient. Si tu passes le robot sur un autre réseau et que ça ne marche pas, il revient sur le précédent.
- **Assistant de calibration.** Étape par étape, tu règles les limites de course, la position de repos, puis les vitesses et l'accélération de chaque axe pendant que le robot te les montre. Tu peux tout refaire plus tard dans Réglages → Mouvement.
- **Ton câblage.** Choisis les broches des servos, inverse un axe ou règle la course d'un servo dans Réglages → Matériel → Câblage.

## Au quotidien

- **Mises à jour en un geste.** L'écran principal te prévient quand une nouvelle version sort, et **Mettre à jour** l'installe par le Wi-Fi. Les réglages et la calibration sont conservés, et si la mise à jour échoue, le robot garde son firmware actuel. Chaque robot suit le canal Stable ou Bêta.
- **Accès à distance (facultatif).** Ouvre la page du robot quand tu n'es pas chez toi, par un réseau privé à toi : Tailscale, NetBird, ou ton propre serveur WireGuard ou Headscale. Demande une carte avec PSRAM. Voir [Accès à distance](remote-access.fr.md).
- **À ton goût.** Donne un nom au robot (son adresse et son hotspot suivent), choisis la couleur de la page, utilise-la en français ou en anglais, et ajoute-la à l'écran d'accueil de ton téléphone.
- **Plusieurs robots.** Chacun a sa propre adresse, comme `http://catwandconnect-3f9a.local/`.

## Home Assistant et autres outils

- **Home Assistant (facultatif).** Pilote le robot, vois son activité et sa prochaine session, et utilise-le dans tes automatisations, avec l'intégration native ou par MQTT. Chacune a un tableau de bord tout prêt. Voir [Configurer Home Assistant](home-assistant.fr.md).
- **API ouverte.** Tout ce que fait la page est accessible à tes propres scripts, en HTTP, WebSocket et MQTT. Voir [API du robot](api.fr.md).

## Aide

- **Page Aide.** Réglages → Robot → Aide t'emmène sur Discord, ou prépare un rapport de bug que tu vérifies, puis l'envoie avec ou sans compte GitHub.
- **Rapport de diagnostic.** La page Infos a un rapport tout prêt sur l'état du robot. Le nom de ton Wi-Fi, tes adresses et tes autres données personnelles y sont masqués.
- **Rien n'est envoyé tout seul.** Un problème que tu décris sur le hotspot de configuration reste sur le robot jusqu'à ce que tu l'envoies.

Plus de détails dans [Obtenir de l'aide](../SUPPORT.fr.md).

## Matériel

- **Cartes :** ESP32, ESP32-S3 et ESP32-C3 ([Quelle carte ?](bom.fr.md#quelle-carte-)). Les cartes ESP8266 ne sont pas compatibles ([ADR 0008](adr/0008-no-esp8266-support.md), en anglais).
- **Mécanisme :** le Mk3, avec deux servos MG996R. L'électronique tient à l'intérieur et un seul connecteur USB-C l'alimente.

## Prévu

- **Pilotage en Bluetooth.**
