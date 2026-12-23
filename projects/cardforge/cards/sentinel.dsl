# CardForge entity card (Phase 12 P12.3, G-03). `voyabon compile` regenerates
# cards/sentinel.json. Enters the board with health and pings on turn start.
card sentinel
name Sentinel
kind entity
health 3
cost 2
trigger turn_start for self damage 1 to enemy
