##########
Exceptions
##########

Most public functions report errors through ``HRESULT`` status values.
Check the result and follow the function's ownership rules before using its
outputs. See :doc:`../api/index` for return-value conventions.

Invalid handles and some internal failures can terminate the process; see
:doc:`bugcheck`.
