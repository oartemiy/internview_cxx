UPDATE internview_schema.refresh_tokens
SET
    token_hash = $2,
    created_at = clock_timestamp(),
    expires_at = $3
WHERE
    token_hash = $1
    AND revoked IS NOT TRUE
    AND expires_at > clock_timestamp()
RETURNING id;
