"""Project Flatline medical-system simulation (headless, data-driven).

Discrete-event simulation of one round's medical pipeline:
casualty generation -> frontline stabilization -> transport -> rear-line
surgery/revive queues with finite capacity, revival windows ticking.

All content (wounds, conditions, drugs, surgeries, treatments, engagements,
scenarios, revive rules, physiology) lives in ../data/*.json.
"""
__version__ = "1.0.0"
