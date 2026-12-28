# language-bindings (delta)

## ADDED Requirements

### Requirement: Wave tank bindings
The C interface, Python and Swift SHALL offer the wave tank, including a callback for the outside
force on the body.

#### Scenario: Force callback
- **WHEN** a Python or Swift function is set as the outside force
- **THEN** it SHALL be called once per step with the time and the state of the body

#### Scenario: Error in a callback
- **WHEN** the Python function raises an exception
- **THEN** `run` SHALL raise that exception
