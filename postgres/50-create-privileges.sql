\set ON_ERROR_STOP on
\connect privileges
BEGIN;
SET LOCAL ROLE program;

CREATE TABLE IF NOT EXISTS privilege
(
    id       SERIAL PRIMARY KEY,
    username VARCHAR(80) NOT NULL UNIQUE,
    status   VARCHAR(80) NOT NULL DEFAULT 'BRONZE'
        CHECK (status IN ('BRONZE', 'SILVER', 'GOLD')),
    balance  INT NOT NULL DEFAULT 0 CHECK (balance >= 0)
);

CREATE TABLE IF NOT EXISTS privilege_history
(
    id             SERIAL PRIMARY KEY,
    privilege_id   INT NOT NULL REFERENCES privilege (id),
    ticket_uid     UUID NOT NULL,
    datetime       TIMESTAMPTZ NOT NULL DEFAULT clock_timestamp(),
    balance_diff   INT NOT NULL,
    operation_type VARCHAR(20) NOT NULL,
    purchase_price INT NOT NULL CHECK (purchase_price >= 0),
    CHECK ((operation_type = 'FILL_IN_BALANCE' AND balance_diff >= 0)
        OR (operation_type = 'DEBIT_THE_ACCOUNT' AND balance_diff <= 0)),
    UNIQUE (privilege_id, ticket_uid, operation_type)
);

CREATE INDEX IF NOT EXISTS privilege_history_account_id_idx
    ON privilege_history (privilege_id, id);

COMMIT;
