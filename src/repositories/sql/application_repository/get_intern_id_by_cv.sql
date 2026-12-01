SELECT
    a.intern_id
FROM
    internview_schema.applications AS a
    JOIN internview_schema.vacancies AS v ON v.id = a.vacancy_id
WHERE
    a.cv_id = $1
    AND v.recruiter_id = $2
GROUP BY
    a.intern_id;

