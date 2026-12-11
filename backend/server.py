import hashlib
import hmac
import json
import os
import secrets
import sqlite3
import time
from contextlib import contextmanager
from functools import wraps
from pathlib import Path

from flask import Flask, jsonify, request
from werkzeug.security import check_password_hash, generate_password_hash

app = Flask(__name__)
BASE_DIR = Path(__file__).resolve().parent
DATA_DIR = BASE_DIR / "data"
DB_PATH = Path(os.environ.get("PIXELGAME_DB_PATH", DATA_DIR / "game_backend.db"))
BALANCE_PATH = BASE_DIR.parent / "data" / "game_balance.json"
SESSION_TTL_SECONDS = 60 * 60 * 24 * 7
app.config["MAX_CONTENT_LENGTH"] = 1024 * 1024


@contextmanager
def get_db():
    conn = sqlite3.connect(DB_PATH, timeout=5)
    conn.row_factory = sqlite3.Row
    try:
        yield conn
    finally:
        conn.close()


def init_db():
    DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    with get_db() as conn:
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS users (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                username TEXT NOT NULL UNIQUE,
                password_hash TEXT NOT NULL,
                role TEXT NOT NULL DEFAULT 'player',
                created_at INTEGER NOT NULL,
                last_login INTEGER NOT NULL
            )
            """
        )
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS sessions (
                token TEXT PRIMARY KEY,
                username TEXT NOT NULL,
                expires_at INTEGER NOT NULL
            )
            """
        )
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS save_data (
                username TEXT PRIMARY KEY,
                payload TEXT NOT NULL,
                updated_at INTEGER NOT NULL
            )
            """
        )
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS game_settings (
                setting_key TEXT PRIMARY KEY,
                setting_value TEXT NOT NULL,
                updated_at INTEGER NOT NULL
            )
            """
        )
        user_columns = {
            row["name"] for row in conn.execute("PRAGMA table_info(users)")
        }
        if "role" not in user_columns:
            conn.execute(
                "ALTER TABLE users ADD COLUMN role TEXT NOT NULL DEFAULT 'player'"
            )

        admin_username = os.environ.get("PIXELGAME_ADMIN_USERNAME", "").strip()
        admin_password = os.environ.get("PIXELGAME_ADMIN_PASSWORD", "")
        if bool(admin_username) != bool(admin_password):
            raise RuntimeError(
                "Set both PIXELGAME_ADMIN_USERNAME and PIXELGAME_ADMIN_PASSWORD."
            )
        if admin_username:
            if not 3 <= len(admin_username) <= 24:
                raise RuntimeError(
                    "PIXELGAME_ADMIN_USERNAME must be 3-24 characters."
                )
            if len(admin_password) < 12 or len(admin_password) > 128:
                raise RuntimeError(
                    "PIXELGAME_ADMIN_PASSWORD must be 12-128 characters."
                )
            now = int(time.time())
            password_hash = hash_password(admin_password)
            conn.execute(
                "UPDATE users SET role = 'player' WHERE role = 'admin' AND username != ?",
                (admin_username,),
            )
            conn.execute(
                """
                INSERT INTO users (username, password_hash, role, created_at, last_login)
                VALUES (?, ?, 'admin', ?, ?)
                ON CONFLICT(username) DO UPDATE SET
                    password_hash = excluded.password_hash,
                    role = 'admin'
                """,
                (admin_username, password_hash, now, now),
            )
            conn.execute("DELETE FROM sessions WHERE username = ?", (admin_username,))
        conn.commit()


def hash_password(password: str) -> str:
    return generate_password_hash(password, method="scrypt")


def verify_password(password: str, stored_hash: str) -> bool:
    if stored_hash.startswith("scrypt:") or stored_hash.startswith("pbkdf2:"):
        return check_password_hash(stored_hash, password)
    legacy_hash = hashlib.sha256(password.encode("utf-8")).hexdigest()
    return hmac.compare_digest(stored_hash, legacy_hash)


def auth_required(fn):
    @wraps(fn)
    def wrapper(*args, **kwargs):
        auth_header = request.headers.get("Authorization", "")
        scheme, separator, credentials = auth_header.partition(" ")
        token = credentials.strip()
        if not separator or scheme.lower() != "bearer" or not token or " " in token:
            return jsonify({"success": False, "error": "Missing bearer token."}), 401

        with get_db() as conn:
            session = conn.execute(
                """
                SELECT sessions.username, sessions.expires_at, users.role
                FROM sessions JOIN users ON users.username = sessions.username
                WHERE sessions.token = ?
                """,
                (token,),
            ).fetchone()

        if not session:
            return jsonify({"success": False, "error": "Invalid token."}), 401

        if session["expires_at"] <= int(time.time()):
            with get_db() as conn:
                conn.execute("DELETE FROM sessions WHERE token = ?", (token,))
                conn.commit()
            return jsonify({"success": False, "error": "Session expired."}), 401

        request.user = {
            "username": session["username"],
            "role": session["role"],
        }
        request.auth_token = token
        return fn(*args, **kwargs)

    return wrapper


@app.get("/api/health")
def health():
    return jsonify({"success": True, "service": "PixelGame backend", "status": "online"})


@app.post("/api/auth/register")
def register():
    payload = request.get_json(silent=True)
    if not isinstance(payload, dict):
        return jsonify({"success": False, "error": "Request body must be a JSON object."}), 400
    username = payload.get("username")
    password = payload.get("password")
    if not isinstance(username, str) or not isinstance(password, str):
        return jsonify({"success": False, "error": "Username and password must be strings."}), 400
    username = username.strip()

    if not username or len(username) < 3 or len(username) > 24:
        return jsonify({"success": False, "error": "Username must be 3-24 characters."}), 400
    if len(password) < 6 or len(password) > 128:
        return jsonify({"success": False, "error": "Password must be 6-128 characters."}), 400

    password_hash = hash_password(password)
    now = int(time.time())
    token = secrets.token_urlsafe(32)

    try:
        with get_db() as conn:
            conn.execute(
                "INSERT INTO users (username, password_hash, role, created_at, last_login) VALUES (?, ?, 'player', ?, ?)",
                (username, password_hash, now, now),
            )
            conn.execute(
                "INSERT INTO sessions (token, username, expires_at) VALUES (?, ?, ?)",
                (token, username, now + SESSION_TTL_SECONDS),
            )
            conn.commit()
    except sqlite3.IntegrityError:
        return jsonify({"success": False, "error": "Username already exists."}), 409

    return jsonify({
        "success": True,
        "message": "Account created successfully.",
        "user": {"username": username, "role": "player"},
        "token": token,
    })


@app.post("/api/auth/login")
def login():
    payload = request.get_json(silent=True)
    if not isinstance(payload, dict):
        return jsonify({"success": False, "error": "Request body must be a JSON object."}), 400
    username = payload.get("username")
    password = payload.get("password")
    if not isinstance(username, str) or not isinstance(password, str):
        return jsonify({"success": False, "error": "Username and password must be strings."}), 400
    username = username.strip()

    with get_db() as conn:
        user = conn.execute(
            "SELECT username, password_hash, role FROM users WHERE username = ?",
            (username,),
        ).fetchone()

    if not user:
        return jsonify({"success": False, "error": "Invalid username or password."}), 401
    if not verify_password(password, user["password_hash"]):
        return jsonify({"success": False, "error": "Invalid username or password."}), 401

    token = secrets.token_urlsafe(32)
    now = int(time.time())
    with get_db() as conn:
        conn.execute("DELETE FROM sessions WHERE username = ?", (username,))
        if not user["password_hash"].startswith(("scrypt:", "pbkdf2:")):
            conn.execute(
                "UPDATE users SET password_hash = ? WHERE username = ?",
                (hash_password(password), username),
            )
        conn.execute(
            "INSERT INTO sessions (token, username, expires_at) VALUES (?, ?, ?)",
            (token, username, now + SESSION_TTL_SECONDS),
        )
        conn.execute(
            "UPDATE users SET last_login = ? WHERE username = ?",
            (now, username),
        )
        conn.commit()

    return jsonify({
        "success": True,
        "message": "Login successful.",
        "user": {"username": username, "role": user["role"]},
        "token": token,
    })


@app.get("/api/profile")
@auth_required
def profile():
    username = request.user["username"]
    with get_db() as conn:
        user = conn.execute(
            "SELECT username, role, created_at, last_login FROM users WHERE username = ?",
            (username,),
        ).fetchone()

    if not user:
        return jsonify({"success": False, "error": "User not found."}), 404

    return jsonify({
        "success": True,
        "user": {
            "username": user["username"],
            "role": user["role"],
            "createdAt": user["created_at"],
            "lastLogin": user["last_login"],
        },
    })


def validate_game_balance(data):
    if not isinstance(data, dict):
        return False
    classes = data.get("classes")
    world = data.get("world")
    gem_store = data.get("gemStore")
    if not isinstance(classes, dict) or not all(
        name in classes for name in ("knight", "lancer", "tanker")
    ):
        return False
    if not isinstance(world, dict) or not isinstance(
        world.get("combatMaps"), list
    ) or len(world["combatMaps"]) != 3:
        return False
    tower = world.get("tower")
    if not isinstance(tower, dict) or not isinstance(
        tower.get("bosses"), list
    ) or len(tower["bosses"]) != 25:
        return False
    if not isinstance(gem_store, dict) or not isinstance(
        gem_store.get("packages"), list
    ) or not gem_store["packages"]:
        return False
    climate = data.get("climate")
    if not isinstance(climate, dict) or not isinstance(
        climate.get("seasons"), list
    ) or len(climate["seasons"]) != 4 or not isinstance(
        climate.get("weather"), list
    ) or len(climate["weather"]) != 3:
        return False
    if not isinstance(world.get("enemyPackSizeMin"), int) or not isinstance(
        world.get("enemyPackSizeMax"), int
    ) or not 5 <= world["enemyPackSizeMin"] <= world["enemyPackSizeMax"] <= 8:
        return False
    combat = data.get("combat")
    if not isinstance(combat, dict) or not isinstance(
        combat.get("enemyAttackRanges"), dict
    ) or not isinstance(combat.get("enemyDetectionRanges"), dict):
        return False
    return all(
        isinstance(data.get(section), dict)
        for section in ("loot", "progression")
    )


@app.get("/api/game/balance")
@auth_required
def load_game_balance():
    with get_db() as conn:
        saved = conn.execute(
            "SELECT setting_value FROM game_settings WHERE setting_key = 'game_balance'"
        ).fetchone()
    if saved:
        balance = json.loads(saved["setting_value"])
    else:
        with BALANCE_PATH.open("r", encoding="utf-8") as source:
            balance = json.load(source)
    return jsonify({"success": True, "gameBalance": balance})


@app.put("/api/admin/game-balance")
@auth_required
def update_game_balance():
    if request.user["role"] != "admin":
        return jsonify({"success": False, "error": "Administrator access required."}), 403
    payload = request.get_json(silent=True)
    if not isinstance(payload, dict) or not validate_game_balance(
        payload.get("gameBalance")
    ):
        return jsonify({"success": False, "error": "Invalid game balance data."}), 400
    try:
        serialized = json.dumps(
            payload["gameBalance"], ensure_ascii=False, allow_nan=False
        )
    except (TypeError, ValueError):
        return jsonify({"success": False, "error": "Game balance must be valid JSON."}), 400

    with get_db() as conn:
        conn.execute(
            """
            INSERT INTO game_settings (setting_key, setting_value, updated_at)
            VALUES ('game_balance', ?, ?)
            ON CONFLICT(setting_key) DO UPDATE SET
                setting_value = excluded.setting_value,
                updated_at = excluded.updated_at
            """,
            (serialized, int(time.time())),
        )
        conn.commit()
    return jsonify({"success": True, "message": "Game balance updated."})


@app.get("/api/save")
@auth_required
def load_save():
    username = request.user["username"]
    with get_db() as conn:
        record = conn.execute(
            "SELECT payload FROM save_data WHERE username = ?",
            (username,),
        ).fetchone()

    if not record:
        return jsonify({"success": True, "saveData": {}, "exists": False})

    return jsonify({
        "success": True,
        "saveData": json.loads(record["payload"]),
        "exists": True,
    })


@app.post("/api/save")
@auth_required
def save_game():
    username = request.user["username"]
    payload = request.get_json(silent=True)
    if isinstance(payload, dict):
        save_data = payload.get("saveData", payload)
    else:
        return jsonify({"success": False, "error": "Request body must be a JSON object."}), 400

    if not isinstance(save_data, dict):
        return jsonify({"success": False, "error": "saveData must be a JSON object."}), 400

    serialized = json.dumps(save_data, ensure_ascii=False)
    now = int(time.time())

    with get_db() as conn:
        conn.execute(
            "INSERT INTO save_data (username, payload, updated_at) VALUES (?, ?, ?) "
            "ON CONFLICT(username) DO UPDATE SET payload = excluded.payload, updated_at = excluded.updated_at",
            (username, serialized, now),
        )
        conn.commit()

    return jsonify({"success": True, "message": "Save data stored successfully.", "username": username})


@app.post("/api/auth/logout")
@auth_required
def logout():
    with get_db() as conn:
        conn.execute("DELETE FROM sessions WHERE token = ?", (request.auth_token,))
        conn.commit()
    return jsonify({"success": True, "message": "Logged out."})


init_db()

if __name__ == "__main__":
    app.run(host=os.environ.get("PIXELGAME_HOST", "127.0.0.1"), port=5000, debug=False)
