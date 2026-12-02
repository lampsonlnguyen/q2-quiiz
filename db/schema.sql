PRAGMA foreign_keys=ON;
CREATE TABLE IF NOT EXISTS entity(
 id TEXT PRIMARY KEY, kind TEXT NOT NULL, label TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS alias(
 entity_id TEXT NOT NULL REFERENCES entity(id), label TEXT NOT NULL,
 language TEXT NOT NULL DEFAULT '', PRIMARY KEY(entity_id,label,language)
);
CREATE INDEX IF NOT EXISTS alias_label ON alias(label);
CREATE TABLE IF NOT EXISTS fact(
 entity_id TEXT NOT NULL REFERENCES entity(id), predicate TEXT NOT NULL,
 value TEXT NOT NULL, source_url TEXT NOT NULL, license TEXT NOT NULL,
 retrieved_at TEXT NOT NULL,
 PRIMARY KEY(entity_id,predicate,value,source_url)
);
CREATE TABLE IF NOT EXISTS question(
 id TEXT PRIMARY KEY, entity_id TEXT REFERENCES entity(id), category TEXT NOT NULL,
 prompt TEXT NOT NULL, answer TEXT NOT NULL, distractor1 TEXT NOT NULL,
 distractor2 TEXT NOT NULL, distractor3 TEXT NOT NULL,
 source_url TEXT NOT NULL, license TEXT NOT NULL,
 CHECK(answer<>distractor1 AND answer<>distractor2 AND answer<>distractor3
 AND distractor1<>distractor2 AND distractor1<>distractor3 AND distractor2<>distractor3)
);
CREATE INDEX IF NOT EXISTS question_entity ON question(entity_id,category);
PRAGMA user_version=1;
