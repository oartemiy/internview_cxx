SELECT
    u.id,
    u.role,
    u.password_version
FROM
    internview_schema.users AS u
    JOIN internview_schema.refresh_tokens AS t ON t.user_id = u.id
WHERE
    t.token_hash = $1
FOR UPDATE OF u;
