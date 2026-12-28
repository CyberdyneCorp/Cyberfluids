# documentation-site (delta)

## ADDED Requirements

### Requirement: Published documentation site
The project SHALL publish its documentation as a searchable static site on GitHub Pages, built from
the Markdown in `docs/`. It SHALL cover installation, the underlying method, a guide for each
physical model, the API of each language surface, the studio, backends and validation.

#### Scenario: Site deploys from the default branch
- **WHEN** a change to the documentation reaches `main`
- **THEN** CI SHALL build the site and deploy it to GitHub Pages

#### Scenario: Broken links are caught
- **WHEN** a pull request introduces a broken internal link
- **THEN** the documentation build SHALL fail

### Requirement: Generated C++ reference
The site SHALL include a reference generated from the documentation comments in the public C++
headers.

#### Scenario: Header documentation is browsable
- **WHEN** a reader follows the C++ reference link on the site
- **THEN** the classes and functions of the public headers SHALL be listed with their comments
