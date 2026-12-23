# CardForge condition showcase card (Phase 12 P12.4, G-04): extra damage only
# when the opponent is at 8 HP or less.
card execute
name Execute
cost 2
condition enemy_hp_at_most 8 damage 5 to enemy
