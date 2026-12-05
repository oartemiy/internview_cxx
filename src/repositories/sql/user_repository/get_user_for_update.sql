SELECT
    *
FROM
    internview_schema.users
WHERE
    id = $1
FOR UPDATE;
