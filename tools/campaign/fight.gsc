// The native host supplies a current, visible opponent and schedules the
// next decision. Keep animation selection and magazine state in the VM.
#using_animtree ("generic_human");

engage()
{
    if (!isdefined(self.weapon) || !isdefined(self.enemy))
        return;
    gun = anim.aiweapon[tolower(self.weapon)];
    if (!isdefined(gun) || self.weapon == "none")
        return;
    range = weaponmaxdist(self.weapon);
    if (range > 0 && distance(self.origin,self.enemy.origin) > range)
    {
        self.campaignTarget = undefined;
        return;
    }
    stance = self getstance();
    if (stance == "crouch")
        clips = self animscripts\weaponlist::crouchAimShootAnims();
    else
        clips = self animscripts\weaponlist::standAimShootAnims();

    if (!isdefined(self.campaignGun) || self.campaignGun != self.weapon)
    {
        self.campaignGun = self.weapon;
        self animscripts\weaponlist::RefillClip();
    }
    if (!isdefined(self.campaignTarget) || self.campaignTarget != self.enemy)
    {
        self.campaignTarget = self.enemy;
        self.campaignBurst = 0;
        if (isdefined(anim.missTime))
        {
            if (gun["type"] == "bolt")
                self maps\_gameskill::resetAccuracyBolt();
            else
                self maps\_gameskill::resetAccuracyAuto();
        }
        self setanim(clips["aim_straight"],1,0);
        if (isdefined(anim.missTime) && self.enemy == level.player)
            self campaignpause(self animscripts\weaponlist::waitAfterShot(), gun["type"], self.accuracy,
                self.baseAccuracy, anim.difficultyBasedAccuracy, anim.baseAccuracyBolt, self.anim_missTime);
        else
            self campaignpause(self animscripts\weaponlist::waitAfterShot());
        return;
    }
    if (self.bulletsInClip <= 0)
    {
        if (stance == "prone")
            clip = %reload_prone_rifle;
        else if (stance == "crouch")
            clip = %reload_crouch_rifle;
        else
            clip = %reload_stand_rifle;
        self setanim(clip,1,0);
        self campaignpause(getanimlength(clip));
        self animscripts\weaponlist::RefillClip();
        self.campaignBurst = 0;
        return;
    }
    if (self.grenadeammo > 0 && isdefined(anim.playerGrenadeBaseTime))
    {
        if (!isdefined(level.campaignGrenadeTime))
            level.campaignGrenadeTime = gettime() + anim.playerGrenadeBaseTime;
        if (gettime() >= level.campaignGrenadeTime && self campaignthrow())
        {
            self.grenadeammo--;
            if (stance == "stand")
                clip = %stand_grenade_throw;
            else
                clip = %crouch_grenade_throw;
            self setanim(clip,1,0);
            self campaignpause(getanimlength(clip));
            level.campaignGrenadeTime = gettime() + anim.playerGrenadeBaseTime + randomint(anim.playerGrenadeRangeTime);
            return;
        }
    }
    if (self.campaignBurst <= 0)
    {
        self.campaignBurst = 1;
        if (gun["type"] == "auto")
            self.campaignBurst = self animscripts\combat_utility::getNumShots();
    }
    delay = self animscripts\weaponlist::shootAnimTime();
    accuracy = self.accuracy;
    if (self.enemy == level.player && isdefined(anim.missTime))
    {
        // The actor's playerInvul thread owns miss timing and recovery.
        if (self.anim_missTime > 0)
            accuracy = 0;
        if (gun["type"] == "bolt" && isdefined(level.hurtTime) &&
            gettime() < level.hurtTime + anim.minimumBoltPlayerProtectionTime)
            accuracy = 0;
        if (level.player.invul || maps\_utility::flag("player_is_invulnerable"))
            accuracy = 0;
    }
    if (isdefined(self.campaignLastOrigin) && self.campaignLastOrigin != self.origin)
        accuracy *= anim.runAccuracyMult;
    self.campaignLastOrigin = self.origin;
    if (!self campaignshot(accuracy))
        return;
    self setanim(clips["shoot_straight"],1,0);
    self.bulletsInClip--;
    self.campaignBurst--;
    if (accuracy > 0 && gun["type"] == "bolt" && self.enemy == level.player && isdefined(anim.accuracyIncreaseBolt))
    {
        limit = self.baseAccuracy * level.axis_accuracy * anim.difficultyBasedAccuracy;
        self.accuracy += anim.accuracyIncreaseBolt * self.baseAccuracy;
        if (self.accuracy > limit)
            self.accuracy = limit;
    }
    if (self.campaignBurst <= 0)
        delay += self animscripts\weaponlist::waitAfterShot();
    self campaignpause(delay);
}

react(weapon, part, amount, yaw, direction, fatal)
{
    // Grenades have projectile definitions but no rifle animation entry.
    if (part == "none" && !isdefined(anim.aiweapon[tolower(weapon)]))
        anim.aiweapon[tolower(weapon)]["type"] = "explosive";
    // PlayHitAnimation and playDeathAnim are normally entered after
    // initAnimTree has transferred the current cover pose to pain.
    if (!isdefined(self.anim_painspecial))
    {
        self.anim_painspecial = "none";
        if (!fatal && isdefined(self.anim_special))
            self.anim_painspecial = self.anim_special;
    }
    self.damageWeapon = weapon;
    self.damageLocation = part;
    self.damageTaken = amount;
    self.damageYaw = yaw;
    self.damageDir = direction;
    if (fatal)
    {
        self animscripts\shared::DropAIWeapon();
        self animscripts\death::playDeathAnim("deathanim",randomint(100));
    }
    else
        self animscripts\pain::PlayHitAnimation();
}

// A scripted firing position can have a point target and no visible
// enemy. Let the installed animation script own aim, sight and timing.
arrive()
{
    if (!isdefined(self.panzer_node) || (!isdefined(self.panzer_pos) && !isdefined(self.panzer_ent)))
        return;
    self endon("death");
    self animscripts\exposedcombat::panzerGuyShootsTarget();
}
