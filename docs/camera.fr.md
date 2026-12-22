# Caméra

Joue avec ton chat depuis une autre pièce : tourne une caméra IP vers le coin de jeu, et l'écran principal du robot affiche son image derrière le joystick. La caméra est facultative, et rien n'est enregistré.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une caméra IP sur ton Wi-Fi | Elle doit donner un flux **MJPEG** ou un instantané **JPEG** à une adresse `http://`. Un vieux téléphone Android ou un ESP32-CAM conviennent aussi. Ta caméra ne donne que du **RTSP** (la plupart des caméras de marque récentes) ? Ajoute [go2rtc](#caméras-rtsp), gratuit. |
| Son adresse | Voir [Trouver l'adresse de la caméra](#trouver-ladresse-de-la-caméra). |
| Un robot avec PSRAM, si la caméra demande un mot de passe ou si tu veux la voir loin de chez toi | Une ESP32-S3 **N16R8** ou **N8R8** : voir [Quelle carte ?](bom.fr.md#quelle-carte-). |

Le robot n'a pas de support de caméra : pose-la sur une étagère ou un mur à côté.

## La configurer

1. Ouvre l'adresse de la caméra dans le navigateur de ton téléphone : elle doit afficher l'image.
2. Sur la page du robot, ouvre **Réglages → Matériel → Caméra**.
3. Colle l'adresse dans **Adresse de la caméra** et choisis le **Type d'image** : **Flux vidéo (MJPEG)** ou **Instantané (JPEG, chaque seconde)**.
4. Si la caméra demande un identifiant, saisis son nom d'utilisateur et son mot de passe.
5. Touche **Enregistrer**, puis reviens à l'écran principal : l'image est derrière le joystick.

<details markdown="1">
<summary>Changer ou retirer la caméra plus tard</summary>

- **Nouveau chemin ou type d'image :** laisse les champs de l'identifiant vides, le robot garde celui enregistré.
- **Autre caméra** (autre adresse IP, autre nom ou autre port) : saisis son identifiant. Le robot n'envoie jamais celui d'une caméra à une autre.
- **Oublier l'identifiant de la caméra** efface l'identifiant, **Retirer la caméra** efface tout.

</details>

## Sur l'écran principal

- **Fais glisser le joystick sur l'image**, comme d'habitude. **Joystick seul** masque l'image et **Afficher la caméra** la ramène ; chaque téléphone retient son choix.
- **Téléphone à l'horizontale :** l'image remplit l'écran, avec le joystick et **Ranger** par-dessus. Le bouton de rotation dans le coin de l'image le fait pour toi (sur un iPhone, il te rappelle de tourner le téléphone).
- **Sur un ordinateur**, dans une fenêtre large, l'image prend l'essentiel de l'écran et les commandes sont dans une colonne à droite.

## Via le robot ou directement depuis la caméra

Sur une carte avec PSRAM, **Afficher l'image via le robot** est coché par défaut : le robot va chercher l'image et la transmet à ton téléphone. Ainsi :

- **L'identifiant de la caméra reste sur le robot** : ton téléphone ne le voit jamais.
- **Ça marche loin de chez toi**, avec l'[accès à distance](remote-access.fr.md).
- **Deux téléphones à la fois** peuvent afficher l'image.

Ton téléphone charge l'image directement depuis la caméra, à la maison seulement et sans identifiant, quand la carte n'a pas de PSRAM, quand l'adresse commence par `https://` ou quand tu décoches la case.

<details markdown="1">
<summary>Vie privée : qui voit quoi</summary>

- Rien n'est enregistré et il n'y a pas de son. Le robot ne se connecte à la caméra que pendant qu'une page affiche l'image.
- Toute personne qui peut ouvrir la page du robot peut voir l'image et lire l'adresse de la caméra, mais jamais son identifiant. Il n'est jamais non plus dans le log ni dans le rapport de diagnostic.
- Un [code PIN des réglages](features.fr.md#sécurité) empêche tes invités de changer la caméra.

</details>

## Trouver l'adresse de la caméra

Cherche sur le web le modèle de ta caméra avec « MJPEG URL » ou « snapshot URL », ou regarde dans son application ou sa page web. Quelques adresses courantes :

| Caméra | Flux (MJPEG) | Instantané (JPEG) |
|---|---|---|
| Téléphone Android avec l'application *IP Webcam* | `http://<ip-du-téléphone>:8080/video` | `http://<ip-du-téléphone>:8080/shot.jpg` |
| ESP32-CAM (exemple CameraWebServer) | `http://<ip-de-la-caméra>:81/stream` | `http://<ip-de-la-caméra>/capture` |
| En passant par go2rtc | `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<ip-de-go2rtc>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

Utilise l'adresse IP de la caméra et donne-lui une adresse fixe dans ta box (une *réservation DHCP*), pour qu'elle ne change pas. Une adresse `https://` ne marche que si ton téléphone fait confiance au certificat de la caméra.

## Caméras RTSP

Les navigateurs ne savent pas lire le RTSP. [go2rtc](https://github.com/AlexxIT/go2rtc), gratuit, le transforme en flux MJPEG ; il tourne sur un ordinateur toujours allumé, comme un serveur Home Assistant, un Raspberry Pi ou un NAS. Le mot de passe de la caméra reste dans go2rtc, donc ça marche aussi avec un robot sans PSRAM.

<details markdown="1">
<summary>Configurer go2rtc</summary>

1. Installe go2rtc : sur Home Assistant OS, ajoute l'application go2rtc depuis le [dépôt d'applications d'AlexxIT](https://github.com/AlexxIT/hassio-addons) ; ailleurs, utilise son image Docker ou son exécutable (voir son README).
2. Dans son fichier `go2rtc.yaml`, ajoute ta caméra, et un second flux qui la convertit en MJPEG :

    ```yaml
    streams:
      cat_cam: rtsp://utilisateur:motdepasse@192.168.1.50:554/stream1
      cat_cam_mjpeg: ffmpeg:cat_cam#video=mjpeg
    ```

    L'adresse RTSP et son chemin (`/stream1` ici) sont dans la notice de ta caméra.
3. Ouvre la page de go2rtc, `http://<ip-de-go2rtc>:1984/`, et vérifie que `cat_cam_mjpeg` s'affiche.
4. Dans les réglages du robot, utilise `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` comme **Flux vidéo (MJPEG)**.

La page de go2rtc est ouverte à tout ton réseau par défaut ; consulte son README pour la protéger.

</details>

## Où placer la caméra

- **Tournée vers le coin de jeu**, assez large pour voir toute la portée de la baguette.
- **Hors de portée du chat**, câble caché.
- **Pas face à une fenêtre**, sinon le chat apparaît comme une ombre.
- **Près de ton Wi-Fi.**

## Dans Home Assistant

Le robot n'envoie pas sa caméra à Home Assistant : ajoute-la là-bas avec sa propre intégration, puis choisis-la dans la carte caméra du tableau de bord tout prêt. Voir [Ajouter ta caméra](home-assistant.fr.md#ajouter-ta-caméra-facultatif).

## Dépannage

| Problème | Que faire |
|---------|---------------|
| *L'image de la caméra ne se charge pas* | Ouvre l'adresse dans le navigateur du même téléphone. Pas d'image non plus : l'adresse est fausse ou la caméra est éteinte. Loin de chez toi : il faut que [le robot relaie l'image](#via-le-robot-ou-directement-depuis-la-caméra). |
| *La caméra refuse l'identifiant du robot* | Saisis de nouveau le nom d'utilisateur et le mot de passe dans Réglages → Matériel → Caméra. |
| *Le robot n'arrive pas à joindre la caméra* | Vérifie que la caméra est allumée et que son adresse et son port sont justes. La page continue d'essayer toute seule. |
| *La réponse de la caméra n'est pas une image* | L'adresse donne une page web : vérifie son chemin (par exemple `/stream` ou `/capture`) et le type d'image. |
| *Trop de téléphones affichent la caméra* | Touche **Joystick seul** sur un autre téléphone. |
| L'image s'affiche sur un téléphone mais pas sur un autre | Sans le relais, beaucoup de caméras bon marché ne servent qu'un téléphone à la fois : ferme la page sur l'autre, ou passe par [go2rtc](#caméras-rtsp). |
| L'image ne bouge jamais | L'adresse donne un instantané : choisis **Instantané (JPEG, chaque seconde)**. |
| Un instantané affiche parfois une erreur | La caméra met du temps à répondre : utilise son flux MJPEG si elle en a un. |
| Les réglages refusent l'adresse ou l'identifiant | `rtsp://` demande [go2rtc](#caméras-rtsp). Un identifiant demande une carte avec PSRAM et une adresse `http://`. |
