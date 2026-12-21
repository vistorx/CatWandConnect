# Accès à distance

L'accès à distance ouvre la page du robot quand tu n'es pas chez toi : vérifie qu'il va bien, lance une session de jeu ou range-le depuis le travail ou en vacances. Il est facultatif et désactivé tant que tu ne l'actives pas.

Le robot utilise [Tailscale](https://tailscale.com/), un réseau privé gratuit pour tes propres appareils (un *tailnet*). Le robot rejoint ton tailnet comme un appareil à part entière, et ton téléphone le rejoint avec l'application Tailscale. Seuls tes appareils peuvent joindre le robot ; rien n'est ouvert sur ta box et aucun service CatWandConnect ne passe au milieu.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une carte avec PSRAM | Une ESP32-S3 avec 8 Mo de PSRAM, comme l'ESP32-S3-DevKitC-1 **N16R8** ou **N8R8** (le **R8** du nom, c'est la PSRAM). L'accès à distance a besoin de cette mémoire en plus : sur une carte sans PSRAM, il reste désactivé et la configuration n'est pas proposée. Voir [Quelle carte ?](bom.md#quelle-carte-). |
| Un téléphone ou un ordinateur sur le Wi-Fi du robot | Pour la configuration, une dizaine de minutes. |
| Un compte Tailscale | Gratuit pour un usage personnel. La configuration le crée avec toi. |
| L'application Tailscale sur ton téléphone | La configuration te donne les liens vers l'App Store et Google Play. |

## Le configurer

Sur la page du robot, ouvre **Réglages → Réseau → Accès à distance** et touche **Configurer l'accès à distance**. La configuration te guide en six étapes ; **Retour** revient à l'étape précédente et **Annuler** la quitte à tout moment.

### 1. Crée un compte Tailscale gratuit

Touche **Créer un compte Tailscale** et inscris-toi avec un compte Google, Microsoft, Apple ou GitHub. Tu en as déjà un ? Touche **Suivant**.

<!-- screenshot: step 1 -->

### 2. Crée une clé d'authentification

Touche **Ouvrir la page des clés Tailscale**, puis suis la liste à l'écran : **Generate auth key**, laisse **Reusable** et **Ephemeral** désactivés, active **Pre-approved** s'il apparaît, choisis l'expiration la plus longue possible (90 jours au maximum), puis **Generate key** et copie la clé. Elle commence par `tskey-auth-`.

<!-- screenshot: step 2 -->

### 3. Colle la clé

Colle la clé et touche **Connecter** (saisis le code PIN des réglages s'il y en a un). Une clé incorrecte est refusée tout de suite, avec ce qui ne va pas.

<!-- screenshot: step 3 -->

### 4. Attends que le robot rejoigne ton réseau

Le robot rejoint ton tailnet, en général en quelques secondes, une minute au plus. L'étape indique comment il est connecté, ou que faire s'il ne se connecte pas (voir [S'il ne se connecte pas](#sil-ne-se-connecte-pas)).

Si elle affiche la date d'expiration de la clé du robot, touche **Ouvrir la page Machines**, trouve le robot (nommé comme son adresse `.local`, par exemple `catwandconnect-3f9a`), ouvre son menu **⋯** et choisis **Disable key expiry**. Sinon le robot quitte ton tailnet à cette date.

<!-- screenshot: step 4 -->

!!! note "En direct ou via un relais"
    *Connecté (direct)* veut dire que tes appareils joignent le robot directement par internet. *Connecté (via un relais)* veut dire que ça passe par un des relais de Tailscale, ce qui marche partout mais un peu plus lentement. Dans les deux cas, c'est chiffré de bout en bout.

### 5. Installe Tailscale sur ton téléphone

Installe l'application depuis l'**App Store** ou **Google Play**, ouvre-la et connecte-toi avec le même compte qu'à l'étape 1.

<!-- screenshot: step 5 -->

### 6. L'adresse à distance de ton robot

La dernière étape affiche l'adresse à distance du robot, par exemple `http://100.101.102.103/`, avec son QR code : scanne-le avec l'appareil photo de ton téléphone, ou touche **Ouvrir cette adresse**. Ouverte depuis cette adresse, l'étape te propose d'ajouter la page à ton écran d'accueil.

<!-- screenshot: step 6 -->

Quand tu n'es pas chez toi, active l'application Tailscale et ouvre l'adresse. Une fois l'accès à distance activé, **Réglages → Réseau → Accès à distance** propose **Afficher l'adresse à distance et son QR code** pour les retrouver.

## Si la clé expire

Deux semaines avant l'expiration de la clé du robot, l'écran principal affiche un bandeau avec la date. **Que faire** ouvre l'étape où tu désactives son expiration. Si la clé a expiré, le bandeau le dit et **Nouvelle clé** ouvre l'étape de la clé : crée une nouvelle clé et colle-la. **×** masque le bandeau pour une journée. Il n'y a pas de bandeau quand l'accès à distance est désactivé ou que la clé n'expire jamais.

<!-- screenshot: banner -->

## Le désactiver

Dans **Réglages → Réseau → Accès à distance**, décoche **Activé** et appuie sur **Enregistrer**. Le robot quitte ton tailnet tout de suite et oublie sa clé et ses clés d'appareil. Supprime aussi le robot dans la console d'administration Tailscale. Pour réutiliser l'accès à distance, refais la configuration avec une nouvelle clé.

## Bon à savoir

- **Une mise à jour du firmware à distance demande deux confirmations.** Si la mise à jour se passe mal, personne ne sera peut-être près du robot pour le rallumer. Tu peux quand même mettre à jour ; la page te demande de confirmer une deuxième fois.
- **La clé reste sur le robot.** Elle est enregistrée dans la mémoire flash du robot comme ton mot de passe Wi-Fi, et n'est plus jamais affichée, ni dans le log du robot, ni dans le rapport de diagnostic. Le rapport masque aussi l'adresse et le nom du robot sur le tailnet.
- **La caméra marche aussi.** Quand le robot relaie l'image de la caméra (une carte avec PSRAM et une caméra en `http://`, voir [Caméra](camera.fr.md#via-le-robot-ou-directement-depuis-la-caméra)), l'écran principal l'affiche loin de chez toi comme à la maison : le robot va la chercher sur la caméra, sur ton réseau à la maison. Ton téléphone n'a besoin de rien d'autre que Tailscale.
- **Le QR code est fabriqué dans la page.** Aucun service extérieur ne voit l'adresse du robot.
- **À quoi le robot se connecte.** Quand l'accès à distance est activé, et seulement à ce moment-là, le robot se connecte aux serveurs de Tailscale pour trouver tes appareils, et à tes appareils. Quand il est désactivé, il ne se connecte à rien en dehors de chez toi ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)).
- **Jusqu'à 32 appareils.** Le robot garde l'adresse de 32 appareils de ton tailnet au plus. Au-delà, utilise les [règles d'accès](https://tailscale.com/kb/1018/acls) pour que seul ton téléphone puisse joindre le robot : le robot ne reçoit alors que les appareils qui ont le droit de le joindre.

## S'il ne se connecte pas

| État | Que faire |
|------|-------|
| *Connexion…* pendant plus de 2 minutes | Vérifie que le Wi-Fi du robot a accès à internet. Certains réseaux invités ou d'école bloquent Tailscale. |
| *Clé expirée : colle une nouvelle clé* | La clé a déjà servi, a expiré ou a été révoquée. Touche **Créer une nouvelle clé** et colle la nouvelle. |
| *Erreur, nouvel essai en cours* | Le robot réessaie toutes les 30 secondes. Si ça dure, [ouvre une issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) avec le rapport de diagnostic de la page Infos. |
| *Demande une carte avec PSRAM* | Ta carte n'a pas de PSRAM, donc l'accès à distance reste désactivé. Il lui faut une ESP32-S3 avec PSRAM : voir [Quelle carte ?](bom.md#quelle-carte-). |
