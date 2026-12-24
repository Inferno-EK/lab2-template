\set ON_ERROR_STOP on
\connect tickets
BEGIN;
SET LOCAL ROLE program;

CREATE TABLE IF NOT EXISTS ticket
(
    id            SERIAL PRIMARY KEY,
    ticket_uid    UUID UNIQUE NOT NULL,
    username      VARCHAR(80) NOT NULL,
    flight_number VARCHAR(20) NOT NULL,
    price         INT NOT NULL CHECK (price >= 0),
    status        VARCHAR(20) NOT NULL CHECK (status IN ('PAID', 'CANCELED'))
);

CREATE INDEX IF NOT EXISTS ticket_username_id_idx ON ticket (username, id);

COMMIT;
