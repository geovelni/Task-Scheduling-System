CREATE TABLE IF NOT EXISTS tasks (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    name         TEXT NOT NULL,
    type         TEXT NOT NULL CHECK (type IN ('ONCE', 'REPEAT')),
    schedule     TEXT NOT NULL,
    command      TEXT NOT NULL,
    next_run     INTEGER,
    active       INTEGER DEFAULT 1,
    max_duration INTEGER DEFAULT 60,
    agent        TEXT DEFAULT 'local'
);

CREATE TABLE IF NOT EXISTS runs (
    id        INTEGER PRIMARY KEY AUTOINCREMENT,
    task_id   INTEGER NOT NULL,
    start     INTEGER NOT NULL,
    duration  INTEGER,
    exit_code INTEGER,
    result    TEXT
);
