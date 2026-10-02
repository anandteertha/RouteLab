# Policy

`Policy::Load` compiles static destination filters and routes. `Evaluate` drops matching filters first, then chooses the longest matching route. Duplicate canonical route prefixes and destination rewrites are rejected.
