*******************
LwMQ Time Functions
*******************

Functions for elapsed-time measurement.

Header File
===========

.. code:: cpp

   #include <api-lwmq-time.h>

Binaries
========

.. code:: cpp

   api-lwmq-time-1-0.dll

Dependencies
============

.. code:: cpp

   None

Overview
========

Types
-----

.. code:: cpp

    None

Time Functions
--------------

.. code:: cpp

   LMQAPI_(UINT64)
   LmqTimeElapsed (
      const FILETIME* const Then,
      const FILETIME* const Now
      );

   LMQAPI_(UINT64)
   LmqTimeElapsedNs (
      const UINT64 Then,
      const UINT64 Now
      );

   LMQAPI_(UINT64)
   LmqTimeElapsedNsSince (
      const UINT64 Then
      );

   LMQAPI_(UINT64)
   LmqGetTickCountNs (
      VOID
      );

Units and Clock Selection
=========================

``LmqTimeElapsed()`` takes two ``FILETIME`` values and returns their
difference in **100-nanosecond units**. It returns zero if ``Now`` is earlier
than ``Then``.

``LmqGetTickCountNs()`` supplies tick counts for interval measurement.
``LmqTimeElapsedNs()`` subtracts two such counts, and
``LmqTimeElapsedNsSince()`` measures from one count to the current count.
These differences are in nanoseconds and return zero for a reversed interval.
Measurement resolution depends on the Windows clock source.

Use tick counts for elapsed time measurements and ``FILETIME`` for calendar
timestamps. Subtract values from the same clock and use the matching units.

Functions
=========

.. c:function:: UINT64 LmqTimeElapsed(const FILETIME* const Then, const FILETIME* const Now)

    Computes the time between two FILETIME values.

    :param Then: A pointer to the earlier time.

    :param Now: A pointer to the later time.

    The function returns the difference in 100-nanosecond units. It returns zero if Now is earlier than Then or equal to it.

.. code:: cpp

    FILETIME Then;
    FILETIME Now;

    GetSystemTimeAsFileTime(&Then);

    // ...

    GetSystemTimeAsFileTime(&Now);

    UINT64 Elapsed100ns = LmqTimeElapsed(&Then,
                                         &Now);

.. c:function:: UINT64 LmqTimeElapsedNs(const UINT64 Then, const UINT64 Now)

    Computes the time between two tick counts from LmqGetTickCountNs().

    :param Then: The earlier tick count.

    :param Now: The later tick count.

    The function returns the difference in nanoseconds. It returns zero if Now is earlier than Then or equal to it.

.. code:: cpp

    UINT64 Start = LmqGetTickCountNs();

    // ...

    UINT64 ElapsedNs = LmqTimeElapsedNs(Start,
                                        LmqGetTickCountNs());

.. c:function:: UINT64 LmqTimeElapsedNsSince(const UINT64 Then)

    Computes the time from a tick count from LmqGetTickCountNs() to the
    current tick count.

    :param Then: The earlier tick count.

    The function returns the difference in nanoseconds. It returns zero if Then is later than the current tick count.

.. code:: cpp

    UINT64 Start = LmqGetTickCountNs();

    // ...

    UINT64 ElapsedNs = LmqTimeElapsedNsSince(Start);

.. c:function:: UINT64 LmqGetTickCountNs(VOID)

    Gets the current tick count of the performance counter, in nanoseconds.
    Use it to measure intervals. The value is not a calendar time.

    The function returns the tick count. It returns UINT64_MAX if the performance counter is not available.

.. code:: cpp

    UINT64 Start = LmqGetTickCountNs();

.. seealso::

   * :doc:`../../guide/tutorial-files`
     for measuring a file-processing operation with the time API.
   * :doc:`../../guide/performance`
     for measuring a representative messaging workload.
