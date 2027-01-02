-- The career's people who are one of the pictured people of the season database `o`: the same birth date and the
-- same names as a player reads them, whatever ids either side gave them.
INSERT OR IGNORE INTO temp._same (id, pack)
  SELECT m.StaffID, p.StaffID FROM o.Staff_BasicData p CROSS JOIN main.Staff_BasicData m
  WHERE p.StaffID IN (SELECT id FROM temp._face) AND m.DOB_ISO = p.DOB_ISO AND m.DOB_ISO <> '1970-01-01'
    AND COALESCE((SELECT text FROM temp._said WHERE key = m.FirstName), replace(replace(m.FirstName, '[STRING_LITERAL:Value=|', ''), '|]', ''))
      = COALESCE((SELECT text FROM temp._said WHERE key = p.FirstName), replace(replace(p.FirstName, '[STRING_LITERAL:Value=|', ''), '|]', ''))
    AND COALESCE((SELECT text FROM temp._said WHERE key = m.LastName), replace(replace(m.LastName, '[STRING_LITERAL:Value=|', ''), '|]', ''))
      = COALESCE((SELECT text FROM temp._said WHERE key = p.LastName), replace(replace(p.LastName, '[STRING_LITERAL:Value=|', ''), '|]', ''))
  ORDER BY p.StaffID;
