CREATE TABLE "planet_generators" (
	"id"                 INTEGER NOT NULL,
	"planet_id"          INTEGER NOT NULL,
	"label"              TEXT,
	"script_name"        TEXT NOT NULL,
	"properties"         TEXT NOT NULL DEFAULT '{}' CHECK(json_valid("properties")),
	PRIMARY KEY("id"),
    FOREIGN KEY("planet_id") REFERENCES "planets"("id") ON DELETE CASCADE
) STRICT;

ALTER TABLE "planets" DROP COLUMN "generator";
