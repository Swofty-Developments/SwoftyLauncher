-- People are matched by StaffID unless the save holds someone else under it (the game numbers the staff it
-- generates from where the first season ended). temp._renum says which ids of s move to which id.
DROP TABLE IF EXISTS temp._renum;
DROP TABLE IF EXISTS temp._renum_v;
DROP TABLE IF EXISTS temp._other;
CREATE TEMP TABLE _renum (old INTEGER PRIMARY KEY, new INTEGER UNIQUE);
CREATE TEMP TABLE _other AS
  SELECT p.StaffID,
    (SELECT min(t.StaffID) FROM main.Staff_BasicData t
      WHERE t.FirstName = p.FirstName AND t.LastName = p.LastName AND t.DOB_ISO = p.DOB_ISO AND p.DOB_ISO <> '1970-01-01') AS twin,
    m.StaffID IS NOT NULL AS taken
  FROM s.Staff_BasicData p
  LEFT JOIN main.Staff_BasicData m ON m.StaffID = p.StaffID
  LEFT JOIN v.Staff_BasicData o ON o.StaffID = p.StaffID
  WHERE m.StaffID IS NULL OR NOT (
    (m.FirstName = p.FirstName AND m.LastName = p.LastName)
    OR (m.DOB_ISO IS p.DOB_ISO AND p.DOB_ISO <> '1970-01-01')
    OR (o.FirstName IS m.FirstName AND o.LastName IS m.LastName));
INSERT OR IGNORE INTO _renum SELECT StaffID, twin FROM temp._other
  WHERE twin <> StaffID AND twin NOT IN (SELECT StaffID FROM s.Staff_BasicData WHERE StaffID NOT IN (SELECT StaffID FROM temp._other));
INSERT INTO _renum
  SELECT StaffID, row_number() OVER (ORDER BY StaffID) + (SELECT max(x) FROM (
    SELECT max(StaffID) AS x FROM main.Staff_BasicData UNION ALL SELECT max(StaffID) FROM s.Staff_BasicData
    UNION ALL SELECT max(StaffID) FROM v.Staff_BasicData))
  FROM temp._other WHERE taken AND StaffID NOT IN (SELECT old FROM temp._renum);
CREATE TEMP TABLE _renum_v AS SELECT r.old, r.new FROM temp._renum r
  JOIN s.Staff_BasicData p ON p.StaffID = r.old JOIN v.Staff_BasicData o ON o.StaffID = r.old
  WHERE o.FirstName = p.FirstName AND o.LastName = p.LastName;
DROP TABLE temp._other;
