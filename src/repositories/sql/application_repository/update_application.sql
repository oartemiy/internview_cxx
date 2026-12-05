-- Update rows in 'internview_schema.applications' where condition is met
UPDATE
    internview_schema.applications
SET
    cv_id = COALESCE($2, cv_id),
    status = COALESCE($3, status),
    cover_letter = CASE WHEN $4 THEN $5 ELSE cover_letter END,
    updated_at = clock_timestamp()
WHERE
    id = $1
RETURNING
    *;

