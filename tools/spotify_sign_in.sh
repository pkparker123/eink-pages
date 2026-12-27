#!/bin/bash
# Signs your display in to Spotify. Run it in Terminal on a Mac:   bash spotify_sign_in.sh
#
# It asks for permission to READ what you are playing and played lately, and nothing else.
# It talks only to accounts.spotify.com, saves nothing, and puts three lines on the
# clipboard for you to paste into secrets.h.
BACK="http://127.0.0.1:8888/callback"   # must match the Redirect URI in your Spotify app
CAN="user-read-currently-playing%20user-read-recently-played"

echo
echo "From your app at developer.spotify.com/dashboard:"
printf "Paste the Client ID, then press Return: "
read -r ID
printf "Paste the Client Secret, then press Return (it stays hidden): "
read -rs SECRET
echo
ID=$(printf %s "$ID" | tr -cd 'A-Za-z0-9')
SECRET=$(printf %s "$SECRET" | tr -cd 'A-Za-z0-9')
if [ ${#ID} -ne 32 ] || [ ${#SECRET} -ne 32 ]; then
  echo "Both should be 32 letters and numbers. Nothing was sent. Please run this again."
  exit 1
fi

# A random word that must come back unchanged, so nobody can slip in a different sign-in.
CHECK=$(openssl rand -hex 16)
open "https://accounts.spotify.com/authorize?response_type=code&client_id=$ID&scope=$CAN&redirect_uri=http%3A%2F%2F127.0.0.1%3A8888%2Fcallback&state=$CHECK&show_dialog=true"
echo
echo "Your browser is opening Spotify. Check the address starts with https://accounts.spotify.com, then click Agree."
echo "Next you'll see a page that can't be reached. That's expected: its address holds the code we need."
echo
printf "Copy that page's whole address, paste it here, then press Return: "
read -r URL
CODE=$(printf %s "$URL" | sed -n 's/.*[?&]code=\([A-Za-z0-9_-]*\).*/\1/p')
STATE=$(printf %s "$URL" | sed -n 's/.*[?&]state=\([A-Za-z0-9]*\).*/\1/p')
if [ -z "$CODE" ] || [ "$STATE" != "$CHECK" ]; then
  echo "That isn't the address from this sign-in. Please run this again."
  exit 1
fi

# The details go in through a pipe, so they never show in the list of running programs.
ANSWER=$(printf 'user = "%s:%s"\ndata = "grant_type=authorization_code"\ndata = "code=%s"\ndata-urlencode = "redirect_uri=%s"\n' \
  "$ID" "$SECRET" "$CODE" "$BACK" | curl -sS --proto '=https' --max-time 30 --config - https://accounts.spotify.com/api/token)
TOKEN=$(printf %s "$ANSWER" | tr -d '\n' | sed -n 's/.*"refresh_token" *: *"\([^"]*\)".*/\1/p')
if [ -z "$TOKEN" ]; then
  echo "Spotify didn't accept that. It said:"
  printf '%s\n' "$ANSWER" | sed -n 's/.*"error" *: *"\([^"]*\)".*/  \1/p'
  echo "Check the ID and secret, then run this again. Each sign-in address only works once."
  exit 1
fi
printf '#define SPOTIFY_CLIENT_ID      "%s"\n#define SPOTIFY_CLIENT_SECRET  "%s"\n#define SPOTIFY_REFRESH_TOKEN  "%s"\n' "$ID" "$SECRET" "$TOKEN" | pbcopy
echo
echo "Done. Three lines are on your clipboard."
echo "Open secrets.h in Arduino, click at the very end, paste, and save."
echo "If it already has three SPOTIFY lines, delete those first."
echo "They work like a password, so never share them. The sign-in lasts six months."
