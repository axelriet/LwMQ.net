##########
Philosophy
##########

LwMQ gives applications choices about queues, transports, and data handling.
Select the features that match the workload, then test the application under
its expected operating conditions.

Use a single-producer queue when one thread posts to it. Use a multi-producer
queue when several threads share it. Select queue capacity and discard
behavior to define how the application handles overload.

Cache keys are opaque values. Applications can use identifiers or derive
keys from data. Hash-derived keys can collide; decide how the application
handles that possibility.

Compression, encryption, expiration, and read-through callbacks are optional.
Review their documented limits before enabling them. Compression results
depend on the data. Encryption options do not replace an application's
access policy or key management.

Applications can combine the components. For example, a service can expose
a cache through messaging channels. Its protocol, authorization, consistency,
and recovery behavior remain application responsibilities.

.. seealso::

   * :doc:`concepts`
     for the components and the conditions in which to use them.
