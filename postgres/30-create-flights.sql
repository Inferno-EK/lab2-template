\set ON_ERROR_STOP on
\connect flights
BEGIN;
SET LOCAL ROLE program;

CREATE TABLE IF NOT EXISTS airport
(
    id      SERIAL PRIMARY KEY,
    name    VARCHAR(255) NOT NULL,
    city    VARCHAR(255) NOT NULL,
    country VARCHAR(255) NOT NULL,
    UNIQUE (name, city, country)
);

CREATE TABLE IF NOT EXISTS flight
(
    id              SERIAL PRIMARY KEY,
    flight_number   VARCHAR(20) NOT NULL UNIQUE,
    datetime        TIMESTAMP WITH TIME ZONE NOT NULL,
    from_airport_id INT NOT NULL REFERENCES airport (id),
    to_airport_id   INT NOT NULL REFERENCES airport (id),
    price           INT NOT NULL CHECK (price >= 0)
);

INSERT INTO airport (name, city, country)
VALUES ('Шереметьево', 'Москва', 'Россия'),
       ('Пулково', 'Санкт-Петербург', 'Россия')
ON CONFLICT (name, city, country) DO NOTHING;

INSERT INTO flight (flight_number, datetime, from_airport_id, to_airport_id, price)
SELECT 'AFL031', '2021-10-08 20:00:00+03', origin.id, destination.id, 1500
FROM airport origin CROSS JOIN airport destination
WHERE (origin.name, origin.city, origin.country) = ('Пулково', 'Санкт-Петербург', 'Россия')
  AND (destination.name, destination.city, destination.country) = ('Шереметьево', 'Москва', 'Россия')
ON CONFLICT (flight_number) DO NOTHING;

COMMIT;
