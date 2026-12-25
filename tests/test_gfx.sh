#!/bin/sh
set -eu

JULY_GFX_TEST_DIR=$(mktemp -d)
JULY_GFX_TEST_BIN=$(realpath "$1")
export JULY_GFX_TEST_DIR JULY_GFX_TEST_BIN
trap 'rm -rf "$JULY_GFX_TEST_DIR"' EXIT
mkdir -p "$JULY_GFX_TEST_DIR/config" "$JULY_GFX_TEST_DIR/cache" "$JULY_GFX_TEST_DIR/state"

cat > "$JULY_GFX_TEST_DIR/session.sh" <<'SESSION'
#!/bin/sh
env JULY_VALIDATION=1 VK_LAYER_VALIDATE_SYNC=1 NO_PROXY=127.0.0.1 no_proxy=127.0.0.1 "$JULY_GFX_TEST_BIN" > "$JULY_GFX_TEST_DIR/tests.log" 2>&1
printf '%s\n' "$?" > "$JULY_GFX_TEST_DIR/status"
SESSION
chmod +x "$JULY_GFX_TEST_DIR/session.sh"

if ! dbus-run-session -- env XDG_CONFIG_HOME="$JULY_GFX_TEST_DIR/config" XDG_CACHE_HOME="$JULY_GFX_TEST_DIR/cache" \
    XDG_STATE_HOME="$JULY_GFX_TEST_DIR/state" "$2" --virtual --socket "july-gfx-$$" --width 1600 --height 1000 \
    --no-lockscreen --no-global-shortcuts --no-kactivities --exit-with-session "$JULY_GFX_TEST_DIR/session.sh" \
    > "$JULY_GFX_TEST_DIR/kwin.log" 2>&1; then
    cat "$JULY_GFX_TEST_DIR/kwin.log"
    exit 1
fi
cat "$JULY_GFX_TEST_DIR/tests.log"
exit "$(cat "$JULY_GFX_TEST_DIR/status")"
