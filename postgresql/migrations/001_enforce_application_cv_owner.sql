BEGIN;

ALTER TABLE internview_schema.cvs
    ADD CONSTRAINT cv_id_user_unique UNIQUE (id, user_id);

-- Validate existing applications before replacing the old foreign keys.
ALTER TABLE internview_schema.applications
    ADD CONSTRAINT fk_application_cv_owner FOREIGN KEY (cv_id, intern_id)
    REFERENCES internview_schema.cvs(id, user_id) ON DELETE CASCADE;

ALTER TABLE internview_schema.applications
    DROP CONSTRAINT fk_application_cv,
    DROP CONSTRAINT fk_application_intern;

COMMIT;
