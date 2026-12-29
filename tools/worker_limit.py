"""Limit concurrent work inside one test command, including explicit --jobs."""
import os


def workers(requested):
    if requested < 1:
        raise ValueError('worker count must be positive')
    limit = os.environ.get('COD2_TEST_JOBS')
    if limit is None:
        return requested
    if not limit.isascii() or not limit.isdecimal() or int(limit) < 1:
        raise ValueError('COD2_TEST_JOBS must be a positive integer')
    return min(requested, int(limit))
