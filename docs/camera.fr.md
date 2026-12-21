# Caméra

Joue avec ton chat depuis une autre pièce : avec une caméra IP tournée vers le coin de jeu, l'écran principal du robot affiche l'image de la caméra avec le joystick par-dessus. Tu vois le chat, la baguette et où elle va, et tu fais glisser le joystick sur l'image.

La caméra est facultative et c'est la tienne : toute caméra qui donne un flux MJPEG ou un instantané JPEG en http fonctionne, et les caméras qui ne donnent que du RTSP fonctionnent en passant par [go2rtc](https://github.com/AlexxIT/go2rtc), gratuit. Le robot n'a pas de support de caméra : pose la caméra sur une étagère ou un mur à côté.

!!! note "Vie privée"
    Ton téléphone charge l'image directement depuis la caméra, sur ton réseau à la maison. Le robot garde seulement l'adresse de la caméra : l'image ne passe jamais par lui, rien n'est enregistré, il n'y a pas de son, et rien ne sort de chez toi. L'image s'affiche seulement tant que la page du robot est ouverte sur un téléphone. Toute personne qui peut ouvrir la page du robot peut voir la caméra et lire son adresse : mets un [code PIN des réglages](features.fr.md#sécurité) pour que tes invités ne puissent pas la changer, et ne tourne pas la caméra vers un endroit où l'on veut être tranquille.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une caméra IP sur ton Wi-Fi | Une caméra qui donne un flux **MJPEG** ou un instantané **JPEG** à une adresse `http://`. Pour une caméra qui ne donne que du **RTSP** (la plupart des caméras de marque récentes), ou qui demande un mot de passe, ajoute go2rtc ([plus bas](#caméras-rtsp-et-caméras-avec-mot-de-passe)). Un vieux téléphone Android avec une application de caméra IP, ou un ESP32-CAM, conviennent aussi. |
| Son adresse | Dans sa notice, son application ou sa page web : voir [Trouver l'adresse de la caméra](#trouver-ladresse-de-la-caméra). |

## La configurer

1. Vérifie d'abord l'adresse dans le navigateur de ton téléphone : elle doit afficher l'image de la caméra (une image qui bouge pour un flux).
2. Sur la page du robot, ouvre **Réglages → Matériel → Caméra**.
3. Colle l'adresse dans **Adresse de la caméra**, et choisis le **Type d'image** : **Flux vidéo (MJPEG)** pour un flux, **Instantané (JPEG, chaque seconde)** pour une image fixe que la page recharge chaque seconde.
4. Appuie sur **Enregistrer** (tape le code PIN des réglages s'il y en a un).
5. Reviens à l'écran principal : l'image de la caméra est derrière le joystick.

Pour ne plus l'utiliser, appuie sur **Retirer la caméra** au même endroit.

## Sur l'écran principal

- **Le joystick sur l'image.** Le joystick devient transparent sur l'image de la caméra et fonctionne comme d'habitude : fais glisser, la baguette suit ; relâche, elle s'arrête. Le curseur de vitesse, la session de jeu et Ranger restent en dessous.
- **Joystick seul.** Le bouton dans le coin de l'image passe au joystick seul, et revient avec **Afficher la caméra**. Chaque téléphone retient son choix. Avec le joystick seul, la page arrête de charger l'image.
- **Sur un ordinateur.** Dans une fenêtre large, l'image prend l'essentiel de l'écran, le joystick est dans son coin en bas à droite, et les positions, la vitesse, la session de jeu et **Ranger** restent dans une colonne à droite.
- **Téléphone tenu à l'horizontale.** L'image remplit l'écran, le joystick est à droite et **Ranger** en bas à gauche. Remets le téléphone droit pour la session de jeu et le curseur de vitesse. Sur un téléphone, le bouton de rotation en haut à droite de l'image le fait pour toi : il passe en plein écran à l'horizontale, puis revient à la verticale. Là où le navigateur ne peut pas tourner la vue (iPhone), il te rappelle de tourner le téléphone.
- **Loin de chez toi.** Avec l'[accès à distance](remote-access.fr.md), la page du robot s'ouvre mais pas l'image de la caméra : ton téléphone ne peut pas joindre la caméra depuis l'extérieur. Appuie sur **Joystick seul**.

## Trouver l'adresse de la caméra

Cherche sur le web le modèle de ta caméra avec « MJPEG URL » ou « snapshot URL », ou regarde dans son application ou sa page web. Quelques adresses courantes :

| Caméra | Flux (MJPEG) | Instantané (JPEG) |
|---|---|---|
| Téléphone Android avec l'application *IP Webcam* | `http://<ip-du-téléphone>:8080/video` | `http://<ip-du-téléphone>:8080/shot.jpg` |
| ESP32-CAM (exemple CameraWebServer) | `http://<ip-de-la-caméra>:81/stream` | `http://<ip-de-la-caméra>/capture` |
| En passant par go2rtc | `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<ip-de-go2rtc>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

Utilise l'adresse IP de la caméra et donne-lui une adresse fixe dans ta box (une *réservation DHCP*), pour qu'elle ne change pas. Une adresse `https://` ne fonctionne que si la caméra a un certificat auquel ton téléphone fait confiance.

## Caméras RTSP et caméras avec mot de passe

Les navigateurs ne savent pas lire le RTSP, et la plupart refusent d'afficher une image dont l'adresse contient un nom d'utilisateur et un mot de passe (`http://utilisateur:motdepasse@…`) : c'est le cas de Chrome et d'Edge, par exemple. Toute personne qui ouvre la page du robot pourrait aussi lire ce mot de passe. Dans les deux cas, mets [go2rtc](https://github.com/AlexxIT/go2rtc) entre les deux : il est gratuit, tourne sur un ordinateur toujours allumé (un serveur Home Assistant en tant qu'application, un Raspberry Pi, un NAS avec Docker), se connecte à la caméra avec son mot de passe, et donne à tes téléphones un flux MJPEG sans mot de passe.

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

Le mot de passe de la caméra reste alors dans go2rtc. La page de go2rtc est ouverte à tout ton réseau par défaut ; vois son README pour la protéger.

## Où placer la caméra

- **Fixe, tournée vers le coin de jeu**, assez large pour voir toute la portée de la baguette et le chat autour.
- **Hors de portée du chat** : sur une étagère haute ou un mur, câble caché, pour qu'elle ne soit ni renversée ni mâchouillée.
- **Pas face à une fenêtre**, sinon le chat apparaît comme une ombre à contre-jour.
- **Près de ton Wi-Fi** : un flux a besoin d'un signal stable.

## Dans Home Assistant

Home Assistant affiche la caméra avec sa propre intégration (la marque de la caméra, MJPEG IP Camera ou Generic camera), pas en passant par le robot : le robot n'envoie pas l'adresse de la caméra à Home Assistant. Les tableaux de bord tout prêts ont une carte caméra à faire pointer dessus : voir [Ajouter ta caméra](home-assistant.fr.md#ajouter-ta-caméra-facultatif).

## Dépannage

| Problème | Ce qu'il faut vérifier |
|---------|---------------|
| *L'image de la caméra ne se charge pas* | Ouvre l'adresse dans le navigateur du même téléphone. Si elle ne s'affiche pas là non plus, l'adresse, l'IP de la caméra ou son port est faux, ou la caméra est éteinte. Si elle s'affiche là mais pas sur la page du robot, vois les lignes suivantes. |
| L'adresse contient `utilisateur:motdepasse@` | La plupart des navigateurs refusent ces images. Passe par [go2rtc](#caméras-rtsp-et-caméras-avec-mot-de-passe), ou utilise une adresse de la caméra sans mot de passe. |
| Adresse RTSP (`rtsp://…`) | Les réglages la refusent : les navigateurs ne savent pas lire le RTSP. Passe par [go2rtc](#caméras-rtsp-et-caméras-avec-mot-de-passe). |
| Une image fixe qui ne bouge jamais | L'adresse donne un instantané : choisis **Instantané (JPEG, chaque seconde)** comme type d'image. |
| L'*instantané* clignote ou affiche une erreur de temps en temps | La caméra met du temps à répondre : utilise plutôt son flux MJPEG si elle en a un. |
| L'image s'affiche sur un téléphone et pas sur un autre | La caméra ne sert qu'un flux à la fois (beaucoup de caméras bon marché font ça) : ferme la page sur l'autre téléphone, ou passe par go2rtc, qui partage un seul flux avec tous les téléphones. |
| Adresse `https://` | Le téléphone ne fait pas confiance au certificat de la caméra : utilise son adresse `http://`. |
| Loin de chez toi | L'image de la caméra ne s'affiche que sur ton réseau à la maison. |
